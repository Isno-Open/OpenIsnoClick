/* Voir oic_loader.h. Un pilote s'exécute depuis la flash, sans passer par la mémoire vive : la protection de la
 * mémoire (ESP_SYSTEM_MEMPROT) reste entière, et il ne coûte que ses variables. */
#include "oic_loader.h"

#include "sdkconfig.h"

#if !CONFIG_IDF_TARGET_ESP32S3
esp_err_t oic_loader_open(uint32_t flash_addr, const char *id, const oic_host_t *host, const oic_plugin_t **plugin,
                          const oic_click_t **click) {
    (void)click; (void)flash_addr; (void)id; (void)host; (void)plugin;
    return ESP_ERR_NOT_SUPPORTED;
}
#else

#include <string.h>

#include "esp_attr.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_private/cache_utils.h"
#include "hal/cache_hal.h"
#include "hal/cache_ll.h"
#include "hal/mmu_hal.h"
#include "oic_key.h"   /* engendré : OIC_PUBLIC_KEY */
#include "oic_store.h"
#include "psa/crypto.h"

_Static_assert(CONFIG_MMU_PAGE_SIZE == OIC_PLUGIN_MAX_SIZE, "un pilote occupe une page de la MMU");
_Static_assert(sizeof OIC_PUBLIC_KEY == 65, "clef publique P-256 non compressée");

static const char *TAG = "click";
/* Ce que le firmware occupe en mémoire RTC lente (édition de liens d'ESP-IDF) : la zone des pilotes vient après. */
extern int _rtc_slow_length;
#define RTC_SLOW_BASE 0x50000000u

static bool within(uint32_t at, uint32_t len, uint32_t base, uint32_t size) { return at >= base && len <= size && at - base <= size - len; }

/* La tête dit vrai : tout ce qu'elle désigne est dans l'image ou dans la zone réservée. */
static bool coherent(const oic_image_t *im) {
    return im->size >= sizeof *im && im->size % 4 == 0 && im->size <= OIC_PLUGIN_MAX_SIZE - OIC_SIGNATURE_LEN
        && within(im->entry, 1, OIC_PLUGIN_IBUS, im->size)
        && im->ram_init <= im->ram_total && within(im->ram_addr, im->ram_total, OIC_PLUGIN_RAM, OIC_PLUGIN_RAM_SIZE)
        && im->click % 4 == 0 && within(im->click, sizeof(oic_click_t), OIC_PLUGIN_DBUS, im->size)
        && within(im->ram_src, im->ram_init, OIC_PLUGIN_DBUS, im->size)
        && memchr(im->id, 0, sizeof im->id) && memchr(im->version, 0, sizeof im->version);
}

static bool signed_by_us(uint32_t addr, uint32_t size) {
    uint8_t chunk[256], signature[OIC_SIGNATURE_LEN], digest[32];
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t key = PSA_KEY_ID_NULL;
    size_t n = 0;
    bool ok = psa_crypto_init() == PSA_SUCCESS && psa_hash_setup(&hash, PSA_ALG_SHA_256) == PSA_SUCCESS;
    for (uint32_t at = 0; ok && at < size; at += sizeof chunk) {
        size_t part = size - at < sizeof chunk ? size - at : sizeof chunk;
        ok = esp_flash_read(oic_store_flash(), chunk, addr + at, part) == ESP_OK && psa_hash_update(&hash, chunk, part) == PSA_SUCCESS;
    }
    ok = ok && psa_hash_finish(&hash, digest, sizeof digest, &n) == PSA_SUCCESS;
    psa_hash_abort(&hash);
    ok = ok && esp_flash_read(oic_store_flash(), signature, addr + size, sizeof signature) == ESP_OK;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_VERIFY_HASH);
    ok = ok && psa_import_key(&attr, OIC_PUBLIC_KEY, sizeof OIC_PUBLIC_KEY, &key) == PSA_SUCCESS;
    ok = ok && psa_verify_hash(key, PSA_ALG_ECDSA(PSA_ALG_SHA_256), digest, sizeof digest, signature, sizeof signature) == PSA_SUCCESS;
    psa_destroy_key(key);
    return ok;
}

/* Rend la page visible, en instructions et en données, aux adresses où le pilote est lié.
 * NOINLINE_ATTR est indispensable : fondue dans oic_loader_open, cette fonction s'exécuterait depuis la flash qu'elle
 * vient de couper, et la carte redémarre (vu sur une vraie Super le 2026-12-23). L'émulateur ne coupe rien et ne
 * voit pas ce défaut : c'est test/iram.py qui le refuse, sur le binaire. */
static void IRAM_ATTR NOINLINE_ATTR map_page(uint32_t addr) {
    uint32_t done = 0;
    const cache_bus_mask_t bus = cache_ll_l1_get_bus(0, OIC_PLUGIN_DBUS, OIC_PLUGIN_MAX_SIZE) | cache_ll_l1_get_bus(0, OIC_PLUGIN_IBUS, OIC_PLUGIN_MAX_SIZE);
    spi_flash_disable_interrupts_caches_and_other_cpu();
    mmu_hal_unmap_region(0, OIC_PLUGIN_DBUS, OIC_PLUGIN_MAX_SIZE);   /* même place, autre contenu : l'ancien ne doit pas survivre */
    mmu_hal_map_region(0, MMU_TARGET_FLASH0, OIC_PLUGIN_DBUS, addr, OIC_PLUGIN_MAX_SIZE, &done);   /* mêmes entrées pour les deux vues */
    cache_ll_l1_enable_bus(0, bus);
#if !CONFIG_FREERTOS_UNICORE
    cache_ll_l1_enable_bus(1, bus);
#endif
    cache_hal_invalidate_addr(OIC_PLUGIN_DBUS, OIC_PLUGIN_MAX_SIZE);
    cache_hal_invalidate_addr(OIC_PLUGIN_IBUS, OIC_PLUGIN_MAX_SIZE);
    spi_flash_enable_interrupts_caches_and_other_cpu();
}

esp_err_t oic_loader_open(uint32_t flash_addr, const char *id, const oic_host_t *host, const oic_plugin_t **plugin,
                          const oic_click_t **click) {
    oic_image_t im;
    *plugin = NULL;
    *click = NULL;
    if (flash_addr % OIC_PLUGIN_MAX_SIZE) return ESP_ERR_INVALID_ARG;
    if (RTC_SLOW_BASE + (uint32_t)&_rtc_slow_length > OIC_PLUGIN_RAM) return ESP_ERR_NOT_SUPPORTED;   /* place prise par le firmware */
    esp_err_t e = esp_flash_read(oic_store_flash(), &im, flash_addr, sizeof im);
    if (e != ESP_OK) return e;
    if (im.magic != OIC_PLUGIN_MAGIC) return ESP_ERR_NOT_FOUND;
    if (im.abi != OIC_PLUGIN_ABI || im.abi != host->abi || im.chip != OIC_CHIP_ESP32S3) return ESP_ERR_INVALID_VERSION;
    if (!coherent(&im)) return ESP_ERR_INVALID_SIZE;
    if (id && strcmp(im.id, id) != 0) return ESP_ERR_INVALID_ARG;
    if (!signed_by_us(flash_addr, im.size)) {
        ESP_LOGE(TAG, "pilote %s : signature refusée", im.id);
        return ESP_ERR_INVALID_CRC;
    }
    map_page(flash_addr);
    memset((void *)im.ram_addr, 0, im.ram_total);
    memcpy((void *)im.ram_addr, (const void *)im.ram_src, im.ram_init);
    *plugin = ((oic_plugin_entry_t)im.entry)(host);
    *click = (const oic_click_t *)im.click;
    ESP_LOGI(TAG, "pilote %s %s chargé : %u octets", im.id, im.version, (unsigned)im.size);
    return *plugin ? ESP_OK : ESP_FAIL;
}
#endif

/* Voir oic_store.h. */
#include "oic_store.h"

#include <string.h>

#include "esp_flash.h"
#include "esp_flash_chips/esp_flash_types.h"
#include "esp_image_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "oic_plugin.h"

#define SECTOR 0x1000u

static const char *TAG = "click";
static struct { uint32_t at, start, size; bool ok; } w;

bool oic_store_slot(uint32_t *flash_addr) {
    const esp_partition_t *app = esp_ota_get_running_partition();
    esp_image_metadata_t image;
    if (!app || app->size <= OIC_PLUGIN_MAX_SIZE) return false;
    const uint32_t slot = app->address + app->size - OIC_PLUGIN_MAX_SIZE;
    const esp_partition_pos_t pos = { .offset = app->address, .size = app->size };
    if (slot % OIC_PLUGIN_MAX_SIZE || esp_image_get_metadata(&pos, &image) != ESP_OK) return false;
    if (app->address + image.image_len > slot) {
        ESP_LOGE(TAG, "pas de place pour un pilote : l'image du firmware occupe la fin de sa partition");
        return false;
    }
    *flash_addr = slot;
    return true;
}

/* Une copie du pilote de flash d'ESP-IDF, sur le même verrou, pour deux raisons :
 *  - il refuse d'écrire dans la partition qui tourne. Ce garde-fou reste entier pour le reste du firmware ; cette
 *    copie n'écrit que dans la place vérifiée par oic_store_slot ;
 *  - il s'arrête à la taille écrite dans l'image (4 Mo), même quand la table de partitions va plus loin (8 Mo). */
esp_flash_t *oic_store_flash(void) {
    static esp_flash_os_functions_t os;
    static esp_flash_t chip;
    if (!chip.os_func) {
        const esp_partition_t *app = esp_ota_get_running_partition();
        os = *esp_flash_default_chip->os_func;
        os.region_protected = NULL;
        chip = *esp_flash_default_chip;
        if (app && app->address + app->size > chip.size) chip.size = app->address + app->size;
        chip.os_func = &os;
    }
    return &chip;
}

bool oic_store_begin(size_t size) {
    memset(&w, 0, sizeof w);
    if (size <= sizeof(oic_image_t) || size > OIC_PLUGIN_MAX_SIZE || !oic_store_slot(&w.start)) return false;
    w.at = w.start;
    w.size = size;
    w.ok = esp_flash_erase_region(oic_store_flash(), w.start, (size + SECTOR - 1) / SECTOR * SECTOR) == ESP_OK;
    return w.ok;
}

bool oic_store_write(const void *data, size_t len) {
    if (!w.ok || len > w.size - (w.at - w.start)) return w.ok = false;
    w.ok = esp_flash_write(oic_store_flash(), data, w.at, len) == ESP_OK;
    w.at += len;
    return w.ok;
}

bool oic_store_end(void) { return w.ok && w.at - w.start == w.size; }

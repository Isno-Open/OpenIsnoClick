/* Dans la flash, posés par run.sh : à SLOT_BASE, l'Ambient 6, l'OLED C, puis des pilotes à refuser. */
#include <stdio.h>
#include <string.h>

#include "esp_flash.h"
#include "oic_loader.h"

#define SLOT_BASE 0x400000u
#define SLOT(n) (SLOT_BASE + (n) * OIC_PLUGIN_MAX_SIZE)

int ambient6_main(void);
int oledc_main(void);
static int s_fail;

static const oic_plugin_t *load(int slot, const char *id, const oic_host_t *host) {
    const oic_plugin_t *p;
    esp_err_t e = oic_loader_open(SLOT(slot), id, host, &p);
    if (e != ESP_OK) { printf("ÉCHEC %s : %s\n", id, esp_err_to_name(e)); abort(); }
    return p;
}
const oic_plugin_t *ambient6_loaded(const oic_host_t *host) { return load(0, "ambient6-click", host); }
const oic_plugin_t *oledc_loaded(const oic_host_t *host) { return load(1, "oled-c-click", host); }

static void refuse(int slot, const char *id, uint32_t abi, esp_err_t want, const char *what) {
    const oic_host_t host = { .abi = abi };
    const oic_plugin_t *p = NULL;
    esp_err_t e = oic_loader_open(SLOT(slot), id, &host, &p);
    if (e == want && !p) { printf("refusé : %s\n", what); return; }
    printf("ÉCHEC, %s : %s au lieu de %s\n", what, esp_err_to_name(e), esp_err_to_name(want));
    s_fail = 1;
}

void app_main(void) {
    s_fail |= ambient6_main();
    s_fail |= oledc_main();
    esp_flash_erase_region(NULL, 0x700000, 0x1000);   /* une écriture en flash ne doit pas masquer le pilote */
    s_fail |= ambient6_main();                         /* et changer de pilote doit vraiment changer de code */
    refuse(2, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_CRC, "un octet modifié");
    refuse(3, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_CRC, "signé par une autre clef");
    refuse(4, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_CRC, "pas signé");
    refuse(5, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_SIZE, "entrée hors de l'image");
    refuse(6, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_SIZE, "variables hors de la zone réservée");
    refuse(7, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_VERSION, "une autre puce");
    refuse(0, "oled-c-click", OIC_PLUGIN_ABI, ESP_ERR_INVALID_ARG, "le pilote d'une autre Click");
    refuse(0, "ambient6-click", OIC_PLUGIN_ABI + 1, ESP_ERR_INVALID_VERSION, "un autre contrat");
    refuse(9, "ambient6-click", OIC_PLUGIN_ABI, ESP_ERR_NOT_FOUND, "emplacement vide");
    puts(s_fail ? "EMULATEUR : ÉCHEC" : "EMULATEUR : OK");
}

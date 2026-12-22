/* Dans la flash, posés par run.sh : à SLOT_BASE, un pilote par ligne de clicks.inc (engendré), puis des pilotes à
 * refuser, tirés du premier. */
#include <stdio.h>
#include <string.h>

#include "esp_flash.h"
#include "oic_loader.h"

#define SLOT_BASE 0x400000u
#define SLOT(n) (SLOT_BASE + (n) * OIC_PLUGIN_MAX_SIZE)
#define SCRATCH (SLOT_BASE - 0x1000u)   /* un secteur que rien n'utilise */

static int s_fail;

static const oic_plugin_t *load(int slot, const char *id, const oic_host_t *host) {
    const oic_plugin_t *p;
    esp_err_t e = oic_loader_open(SLOT(slot), id, host, &p);
    if (e != ESP_OK) { printf("ÉCHEC %s : %s\n", id, esp_err_to_name(e)); abort(); }
    return p;
}

#define CLICK(n, id) \
    int click_main_##n(void); \
    const oic_plugin_t *click_loaded_##n(const oic_host_t *host) { return load(n, id, host); }
#include "clicks.inc"
#undef CLICK

static const struct { const char *id; int (*essay)(void); } CLICKS[] = {
#define CLICK(n, id) { id, click_main_##n },
#include "clicks.inc"
#undef CLICK
};
#define COUNT ((int)(sizeof CLICKS / sizeof CLICKS[0]))

/* Même ordre que `slots` dans run.sh. */
enum { REFUSED_FLIPPED = COUNT, REFUSED_OTHER_KEY, REFUSED_UNSIGNED, REFUSED_ENTRY, REFUSED_RAM, REFUSED_CHIP, REFUSED_EMPTY };

static void refuse(int slot, const char *id, uint32_t abi, esp_err_t want, const char *what) {
    const oic_host_t host = { .abi = abi };
    const oic_plugin_t *p = NULL;
    esp_err_t e = oic_loader_open(SLOT(slot), id, &host, &p);
    if (e == want && !p) { printf("refusé : %s\n", what); return; }
    printf("ÉCHEC, %s : %s au lieu de %s\n", what, esp_err_to_name(e), esp_err_to_name(want));
    s_fail = 1;
}

void app_main(void) {
    const char *id = CLICKS[0].id;
    for (int i = 0; i < COUNT; i++) s_fail |= CLICKS[i].essay();
    esp_flash_erase_region(NULL, SCRATCH, 0x1000);   /* une écriture en flash ne doit pas masquer le pilote */
    for (int i = 0; i < COUNT; i++) s_fail |= CLICKS[i].essay();   /* et changer de pilote doit vraiment changer de code */
    refuse(REFUSED_FLIPPED, id, OIC_PLUGIN_ABI, ESP_ERR_INVALID_CRC, "un octet modifié");
    refuse(REFUSED_OTHER_KEY, id, OIC_PLUGIN_ABI, ESP_ERR_INVALID_CRC, "signé par une autre clef");
    refuse(REFUSED_UNSIGNED, id, OIC_PLUGIN_ABI, ESP_ERR_INVALID_CRC, "pas signé");
    refuse(REFUSED_ENTRY, id, OIC_PLUGIN_ABI, ESP_ERR_INVALID_SIZE, "entrée hors de l'image");
    refuse(REFUSED_RAM, id, OIC_PLUGIN_ABI, ESP_ERR_INVALID_SIZE, "variables hors de la zone réservée");
    refuse(REFUSED_CHIP, id, OIC_PLUGIN_ABI, ESP_ERR_INVALID_VERSION, "une autre puce");
    refuse(0, "autre", OIC_PLUGIN_ABI, ESP_ERR_INVALID_ARG, "le pilote d'une autre Click");
    refuse(0, id, OIC_PLUGIN_ABI + 1, ESP_ERR_INVALID_VERSION, "un autre contrat");
    refuse(REFUSED_EMPTY, id, OIC_PLUGIN_ABI, ESP_ERR_NOT_FOUND, "emplacement vide");
    puts(s_fail ? "EMULATEUR : ÉCHEC" : "EMULATEUR : OK");
}

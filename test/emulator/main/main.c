/* Dans la flash, posés par run.sh : à SLOT_BASE, un pilote par ligne de clicks.inc (engendré), puis des pilotes à
 * refuser, tirés du premier. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/spi_master.h"
#include "esp_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oic_loader.h"
#include "oic_runtime.h"
#include "oic_store.h"

#define SLOT_BASE 0x400000u
#define SLOT(n) (SLOT_BASE + (n) * OIC_PLUGIN_MAX_SIZE)
#define SCRATCH (SLOT_BASE - 0x1000u)   /* un secteur que rien n'utilise */

static int s_fail;

static const oic_plugin_t *load(int slot, const char *id, const oic_host_t *host) {
    const oic_plugin_t *p;
    const oic_click_t *c;
    esp_err_t e = oic_loader_open(SLOT(slot), id, host, &p, &c);
    if (e != ESP_OK) { printf("ÉCHEC %s : %s\n", id, esp_err_to_name(e)); abort(); }
    if (strcmp(c->id, id) != 0 || !c->name[0] || !c->entity_count) { printf("ÉCHEC %s : déclaration\n", id); abort(); }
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
    const oic_click_t *c = NULL;
    esp_err_t e = oic_loader_open(SLOT(slot), id, &host, &p, &c);
    if (e == want && !p && !c) { printf("refusé : %s\n", what); return; }
    printf("ÉCHEC, %s : %s au lieu de %s\n", what, esp_err_to_name(e), esp_err_to_name(want));
    s_fail = 1;
}

/* GitHub, joué par la flash : l'index à la fin, les pilotes à leurs emplacements. */
#define INDEX_AT 0x7F0000u
static uint32_t s_sizes[COUNT];
static bool s_screen[COUNT];
static int s_gets, s_short;   /* s_short : couper les pilotes d'autant d'octets */
static bool give(uint32_t at, size_t len, oic_sink_t sink, void *ctx) {
    char part[700];   /* ni un secteur, ni un multiple de quatre */
    for (size_t done = 0, n; done < len; done += n) {
        n = len - done < sizeof part ? len - done : sizeof part;
        ESP_ERROR_CHECK(esp_flash_read(NULL, part, at + done, n));
        if (!sink(part, n, ctx)) return false;
    }
    return true;
}
static bool fake_get(const char *url, oic_sink_t sink, void *ctx) {
    const char *file = strrchr(url, '/') + 1;
    s_gets++;
    if (strncmp(file, "index-", 6) == 0) {
        static char index[8192];
        ESP_ERROR_CHECK(esp_flash_read(NULL, index, INDEX_AT, sizeof index - 1));
        return give(INDEX_AT, strlen(index), sink, ctx);
    }
    for (int i = 0; i < COUNT; i++) {
        const size_t n = strlen(CLICKS[i].id);
        if (strncmp(file, CLICKS[i].id, n) == 0 && strcmp(file + n, ".oicp") == 0) return give(SLOT(i), s_sizes[i] - (uint32_t)s_short, sink, ctx);
    }
    return false;
}
static void on_offer(const oic_offer_t *o, void *ctx) {
    ++*(int *)ctx;
    for (int i = 0; i < COUNT; i++) if (strcmp(o->id, CLICKS[i].id) == 0) { s_sizes[i] = o->size; s_screen[i] = o->display; }
}
static bool feed(const char *data, size_t len, void *ix) { return oic_index_feed(ix, data, len); }
static void count(const oic_offer_t *o, void *ctx) { (void)o; ++*(int *)ctx; }
static bool store(const char *data, size_t len, void *ctx) { (void)ctx; return oic_store_write(data, len); }
static bool download(int i, size_t announced) {
    char url[64];
    snprintf(url, sizeof url, "https://github/%s.oicp", CLICKS[i].id);
    return oic_store_begin(announced) && fake_get(url, store, NULL) && oic_store_end();
}
#define CHECK(c, what) do { if (c) printf("téléchargement : %s\n", what); else { printf("ÉCHEC, téléchargement : %s\n", what); s_fail = 1; } } while (0)
static void on_value(const oic_click_t *c, const oic_entity_t *e, float v) { (void)c; (void)e; (void)v; }

static uint32_t s_spi_bits;
esp_err_t __wrap_spi_device_transmit(spi_device_handle_t h, spi_transaction_t *t) { (void)h; s_spi_bits += t->length; return ESP_OK; }

/* Un écran, du téléchargement à la dalle : la première Click qui en a un. Le « firmware » d'ici porte le nom d'un vrai
 * (entities.yaml de l'émulateur), dont les vues sont dans le pilote. */
static float s_opening = 100;
static bool value(const char *entity, oic_value_t *out) {
    if (strcmp(entity, "order.opening") == 0) { out->number = s_opening; return true; }
    if (strcmp(entity, "order.move") == 0) { out->number = 1; return true; }          /* opening */
    if (strcmp(entity, "network.state") == 0) { out->number = 2; return true; }       /* connected */
    if (strcmp(entity, "order.shutter") == 0) { strcpy(out->text, "Salon"); return true; }
    return false;
}
static int lit(void) {
    uint16_t w = 0, h = 0;
    int n = 0;
    uint8_t *image = oic_screen_copy(&w, &h);
    for (int i = 0; image && i < 2 * w * h; i += 2) n += (image[i] | image[i + 1]) != 0;
    free(image);
    return n;
}
static float s_kept = NAN;   /* le premier réglage, la luminosité */
static int s_told;
static void keep(const oic_entity_t *e, float v) { if (strcmp(e->name, "click.screen") == 0) s_kept = v; }
static bool recall(const oic_entity_t *e, float *v) { *v = s_kept; return strcmp(e->name, "click.screen") == 0 && !isnan(s_kept); }
static void on_setting(const oic_click_t *c, const oic_entity_t *e, float v) { (void)c; (void)e; s_told += !isnan(v); }
static void screens(void) {
    static const oic_host_calls_t CALLS = { .get = fake_get, .on_value = on_setting, .value = value, .keep = keep, .recall = recall }, BLIND = { .get = fake_get, .on_value = on_value };
    const char *id = NULL;
    for (int i = 0; i < COUNT && !id; i++) if (s_screen[i]) id = CLICKS[i].id;
    if (!id) return;
    CHECK(oic_start(id, &BLIND) == ESP_OK, "un firmware qui ne donne pas ses valeurs");
    vTaskDelay(pdMS_TO_TICKS(1500));
    CHECK(oic_state() == OIC_STATE_MISSING && !lit(), "ne prend pas une Click à écran");
    CHECK(oic_start(id, &CALLS) == ESP_OK, "un firmware qui les donne");
    for (int i = 0; i < 60 && oic_state() != OIC_STATE_RUNNING; i++) vTaskDelay(pdMS_TO_TICKS(500));   /* l'émulateur écrit lentement */
    vTaskDelay(pdMS_TO_TICKS(1500));
    const int open = lit();
    CHECK(oic_state() == OIC_STATE_RUNNING && open > 0, "télécharge le pilote et dessine");
    CHECK(s_spi_bits >= 96 * 96 * 16, "l'image part vers la dalle");
    s_spi_bits = 0;
    vTaskDelay(pdMS_TO_TICKS(1500));
    CHECK(s_spi_bits == 0, "rien ne part tant que rien ne change");
    s_opening = 5;
    vTaskDelay(pdMS_TO_TICKS(1200));
    CHECK(lit() > 0 && lit() != open && s_spi_bits > 0 && s_spi_bits < 96 * 96 * 16, "le volet bouge : seules ses bandes repartent");
    oic_info_t info;
    CHECK(s_told == 4 && oic_info(&info) && oic_order(info.run, 0, 0.4f), "ses réglages sont annoncés, et se commandent");
    vTaskDelay(pdMS_TO_TICKS(1200));
    CHECK(!lit() && s_kept == 0, "éteinte par l'utilisateur, et retenu");
    oic_stop();
    CHECK(!lit(), "arrêtée, elle ne montre plus rien");
    CHECK(oic_start(id, &CALLS) == ESP_OK, "remise en marche");
    for (int i = 0; i < 60 && oic_state() != OIC_STATE_RUNNING; i++) vTaskDelay(pdMS_TO_TICKS(500));
    vTaskDelay(pdMS_TO_TICKS(1500));
    CHECK(oic_state() == OIC_STATE_RUNNING && !lit(), "le réglage retenu s'applique");
    oic_stop();
}

static void downloads(void) {
    static const oic_host_t HOST = { .abi = OIC_PLUGIN_ABI };
    static const oic_host_calls_t CALLS = { .get = fake_get, .on_value = on_value };
    const oic_plugin_t *p;
    const oic_click_t *c;
    uint32_t slot = 0;
    int offers = 0, fitting = 0;
    static oic_index_t ix;
    oic_index_begin(&ix, on_offer, &offers);
    CHECK(fake_get("https://github/index-x.txt", feed, &ix) && oic_index_end(&ix) && offers == COUNT, "l'index se lit en entier");
    /* Celles que cette carte ne peut pas alimenter ou brancher ne sont pas proposées. */
    CHECK(oic_each_offer(fake_get, count, &fitting) && fitting > 0 && fitting <= COUNT, "seules celles qui vont sur la carte sont proposées");
    CHECK(oic_store_slot(&slot) && slot < SLOT_BASE && slot % OIC_PLUGIN_MAX_SIZE == 0, "une place dans la partition qui tourne");
    for (int i = 0; i < COUNT; i++) {
        CHECK(download(i, s_sizes[i]), CLICKS[i].id);
        CHECK(oic_loader_open(slot, NULL, &HOST, &p, &c) == ESP_OK && strcmp(c->id, CLICKS[i].id) == 0, "écrit, vérifié, chargé");
    }
    s_short = 1;
    CHECK(!download(0, s_sizes[0]) && oic_loader_open(slot, NULL, &HOST, &p, &c) != ESP_OK, "coupé en route : refusé");
    s_short = 0;
    CHECK(!download(0, s_sizes[0] - 1), "plus long qu'annoncé : refusé");
    CHECK(!oic_store_begin(OIC_PLUGIN_MAX_SIZE + 1), "trop gros : refusé");
    CHECK(oic_loader_open(SLOT(0), NULL, &HOST, &p, &c) == ESP_OK, "le reste de la flash est intact");
    /* La tâche entière, sans carte au bout du bus : elle attend le réseau, lit l'index, ne trouve rien, s'arrête. */
    s_gets = 0;
    CHECK(oic_start(OIC_AUTO, &CALLS) == ESP_OK, "recherche lancée");
    vTaskDelay(pdMS_TO_TICKS(1500));
    CHECK(oic_state() == OIC_STATE_WAITING && s_gets == 0, "sans réseau, elle attend");
    oic_network_ready();
    vTaskDelay(pdMS_TO_TICKS(1500));
    CHECK(oic_state() == OIC_STATE_MISSING && s_gets == 1, "avec le réseau, un seul index lu et rien d'inventé");
    oic_stop();
    CHECK(oic_state() == OIC_STATE_OFF, "arrêtée");
    screens();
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
    downloads();
    puts(s_fail ? "EMULATEUR : ÉCHEC" : "EMULATEUR : OK");
}

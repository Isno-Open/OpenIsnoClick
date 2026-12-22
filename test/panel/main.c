/* La dalle, face à un écran qui retient ce qu'on lui envoie. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oic_panel.h"

#define W 24
#define H 20   /* pas un multiple d'une bande : la dernière est plus courte */
static int s_fail;
#define CHECK(c, what) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : %s\n", __LINE__, what); } } while (0)

static struct { uint8_t ram[H * W * 2]; unsigned x, y, w, h, at, sends; int light, lights; bool broken, dark_when_sent; } d;
static bool window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    if (d.broken) return false;
    CHECK(x + w <= W && y + h <= H, "zone hors de la dalle");
    d.x = x; d.y = y; d.w = w; d.h = h; d.at = 0;
    return true;
}
static bool pixels(const uint8_t *px, size_t len) {
    if (d.broken) return false;
    CHECK(d.at + len == 2u * d.w * d.h, "la zone n'est pas remplie juste");
    for (size_t i = 0; i < len; i++, d.at++) d.ram[2 * ((d.y + d.at / 2 / d.w) * W + d.x + d.at / 2 % d.w) + d.at % 2] = px[i];
    d.sends++;
    if (d.light <= 0) d.dark_when_sent = true;
    return true;
}
static bool brightness(uint8_t percent) { if (d.broken) return false; d.light = percent; d.lights++; return true; }
static const oic_plugin_t PLUGIN = { .kind = OIC_KIND_DISPLAY, .window = window, .pixels = pixels, .brightness = brightness };

static float s_level = 50;
static const char *s_pick = "bar";
static uint8_t s_light = 100;
static bool source(const char *entity, oic_value_t *out, void *ctx) { (void)entity; (void)ctx; out->number = s_level; return true; }
static const char *pick(uint8_t *light, void *ctx) { (void)ctx; *light = s_light; return s_pick; }
static const oic_display_t DISPLAY = { source, pick, NULL };

/* Une barre dans la bande du milieu ; une courbe ; un écran d'une autre taille. */
static const oic_widget_t BAR[] = { { .type = OIC_WIDGET_BAR, .x = 0, .y = 9, .w = W, .h = 4, .color = 0x1234, .high = 100, .entity = "level" } };
static const oic_widget_t GRAPH[] = { { .type = OIC_WIDGET_GRAPH, .w = W, .h = H, .color = 0x4321, .high = 100, .column_ms = 500, .entity = "level" } };
static const oic_screen_t SCREENS[] = { { "bar", W, H, BAR, 1 }, { "graph", W, H, GRAPH, 1 }, { "large", 96, 96, BAR, 1 } };

static void same(oic_panel_t *p, const char *what) {
    uint8_t *copy = malloc(sizeof d.ram);
    oic_panel_copy(p, copy);
    CHECK(memcmp(copy, d.ram, sizeof d.ram) == 0, what);
    free(copy);
}
static bool tick(oic_panel_t *p, uint32_t now) { d.sends = 0; d.lights = 0; return oic_panel_tick(p, &DISPLAY, now); }

int main(void) {
    memset(d.ram, 0xEE, sizeof d.ram);
    d.light = -1;
    CHECK(!oic_panel_new(&PLUGIN, W, H + 1, SCREENS, 3), "aucun écran de cette taille : refusé");
    oic_panel_t *p = oic_panel_new(&PLUGIN, W, H, SCREENS, 3);
    CHECK(p, "prête");
    if (!p) return 1;
    CHECK(tick(p, 0) && d.sends == 3 && d.light == 100, "tout part la première fois");
    CHECK(d.dark_when_sent, "la dalle s'allume une fois l'image arrivée");
    same(p, "la dalle montre ce que le moteur a dessiné");
    CHECK(tick(p, 500) && d.sends == 0 && d.lights == 0, "rien de changé : rien n'est envoyé");
    s_level = 80;
    CHECK(tick(p, 1000) && d.sends == 1, "une seule bande change : une seule part");
    same(p, "après un changement");

    s_pick = "graph";
    CHECK(tick(p, 1500) && d.sends == 2, "un autre écran : la bande noire des deux ne repart pas");
    same(p, "l'autre écran");
    int columns = 0;
    for (int x = 0; x < W; x++) { bool lit = false; for (int y = 0; y < H; y++) lit |= d.ram[2 * (y * W + x)]; columns += lit; }
    CHECK(columns == 4, "sa courbe avançait pendant que l'autre était montré");

    s_light = 0;
    CHECK(tick(p, 2000) && d.light == 0 && d.sends == 0, "éteinte : rien à envoyer");
    uint8_t copy[H * W * 2], black[H * W * 2] = { 0 };
    oic_panel_copy(p, copy);
    CHECK(memcmp(copy, black, sizeof black) == 0, "éteinte, elle ne montre rien");
    s_light = 30;
    CHECK(tick(p, 2500) && d.light == 30, "rallumée, atténuée");
    same(p, "rallumée sur l'image à jour");

    s_pick = "bar";   /* une panne ne touche qu'une bande, mais les autres sont peut-être perdues aussi */
    CHECK(tick(p, 2600), "retour au premier écran");
    d.broken = true;
    s_level = 10;
    CHECK(!tick(p, 3000), "une panne se dit");
    oic_panel_copy(p, copy);
    CHECK(memcmp(copy, black, sizeof black) == 0, "on ne sait plus ce qu'elle montre");
    d.broken = false;
    memset(d.ram, 0xEE, sizeof d.ram);
    CHECK(tick(p, 3500) && d.sends == 3, "après une panne, tout repart");
    same(p, "après une panne");

    s_pick = "nothing";
    CHECK(tick(p, 4000) && d.light == 0, "écran inconnu : éteinte");
    s_pick = NULL;
    CHECK(tick(p, 4500) && d.light == 0, "rien à montrer : éteinte");
    oic_panel_free(p);
    if (!s_fail) puts("Dalle : OK");
    return s_fail;
}

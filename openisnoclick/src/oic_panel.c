/* Voir oic_panel.h. */
#include "oic_panel.h"

#include <stdlib.h>
#include <string.h>

#define BAND_ROWS 8   /* une bande en mémoire : 1,5 Ko pour 96 points de large */
#define UNKNOWN   -1

struct oic_panel {
    const oic_plugin_t *plugin;
    uint16_t width, height;
    const oic_view_t *shown;   /* NULL : rien d'entier n'est encore arrivé */
    int brightness;            /* celle de la dalle, ou UNKNOWN */
    uint8_t *band;
    uint32_t *sums;            /* l'empreinte de chaque bande envoyée */
    bool *sent;
    size_t count;
    struct { const char *name; oic_view_t *view; } views[];
};

static size_t bands(const oic_panel_t *p) { return (p->height + BAND_ROWS - 1u) / BAND_ROWS; }

oic_panel_t *oic_panel_new(const oic_plugin_t *plugin, uint16_t width, uint16_t height, const oic_screen_t *screens, size_t count) {
    oic_panel_t *p = calloc(1, sizeof *p + count * sizeof p->views[0]);
    if (!p) return NULL;
    p->plugin = plugin;
    p->width = width;
    p->height = height;
    p->brightness = UNKNOWN;
    p->band = malloc(2u * width * BAND_ROWS);
    p->sums = malloc(bands(p) * sizeof *p->sums);
    p->sent = calloc(bands(p), sizeof *p->sent);
    bool ok = p->band && p->sums && p->sent;
    for (size_t i = 0; ok && i < count; i++) {
        if (screens[i].width != width || screens[i].height != height) continue;
        p->views[p->count].name = screens[i].name;
        ok = (p->views[p->count].view = oic_view_new(&screens[i])) != NULL;
        p->count++;
    }
    if (ok && p->count) return p;
    oic_panel_free(p);
    return NULL;
}
void oic_panel_free(oic_panel_t *p) {
    if (!p) return;
    for (size_t i = 0; i < p->count; i++) free(p->views[i].view);
    free(p->band);
    free(p->sums);
    free(p->sent);
    free(p);
}

static uint32_t fingerprint(const uint8_t *data, size_t len) {   /* FNV-1a */
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < len; i++) h = (h ^ data[i]) * 16777619u;
    return h;
}
static bool send(oic_panel_t *p, const oic_view_t *view) {
    for (size_t i = 0; i < bands(p); i++) {
        const uint16_t y = (uint16_t)(i * BAND_ROWS), rows = p->height - y < BAND_ROWS ? (uint16_t)(p->height - y) : BAND_ROWS;
        const size_t len = 2u * p->width * rows;
        oic_view_render(view, y, rows, p->band);
        const uint32_t sum = fingerprint(p->band, len);
        if (p->sent[i] && p->sums[i] == sum) continue;
        p->sent[i] = false;
        if (!p->plugin->window(0, y, p->width, rows) || !p->plugin->pixels(p->band, len)) return false;
        p->sums[i] = sum;
        p->sent[i] = true;
    }
    return true;
}

bool oic_panel_tick(oic_panel_t *p, const oic_display_t *display, uint32_t now_ms) {
    for (size_t i = 0; i < p->count; i++) oic_view_update(p->views[i].view, display->source, display->ctx, now_ms);
    uint8_t brightness = 0;
    const char *name = display->pick(&brightness, display->ctx);
    const oic_view_t *view = NULL;
    for (size_t i = 0; name && i < p->count; i++) if (strcmp(p->views[i].name, name) == 0) view = p->views[i].view;
    if (!view) brightness = 0;   /* un nom inconnu, ou rien à montrer : éteinte plutôt qu'une image fausse */
    /* L'image d'abord, la lumière ensuite : la dalle ne s'allume pas sur l'image d'avant. */
    bool ok = true;
    if (brightness) {
        ok = send(p, view);
        p->shown = ok ? view : NULL;
    }
    if (ok && brightness != p->brightness) {
        ok = p->plugin->brightness(brightness);
        p->brightness = ok ? brightness : UNKNOWN;
    }
    if (!ok) memset(p->sent, 0, bands(p) * sizeof *p->sent);
    return ok;
}

void oic_panel_copy(const oic_panel_t *p, uint8_t *rgb565_be) {
    if (p->shown && p->brightness > 0) oic_view_render(p->shown, 0, p->height, rgb565_be);
    else memset(rgb565_be, 0, 2u * p->width * p->height);
}

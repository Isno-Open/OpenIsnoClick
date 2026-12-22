#pragma once
/* Une dalle : elle montre un des écrans du firmware, et n'envoie que ce qui change. Unité pure : la dalle est vue par le
 * contrat des pilotes (oic_plugin_t). Un firmware n'en remplit que oic_display_t ; le reste sert à oic_runtime.c. */
#include "oic_plugin.h"
#include "oic_view.h"

/* Ce que le firmware dit de ses écrans. Tout est appelé par la tâche de la Click, toutes les OIC_VIEW_TICK_MS. */
typedef struct {
    oic_source_t source;   /* la valeur de chaque entité */
    /* L'écran à montrer, par son nom dans OIC_SCREENS, et la luminosité, de 0 (dalle éteinte) à 100. */
    const char *(*pick)(uint8_t *brightness, void *ctx);
    void *ctx;
} oic_display_t;

typedef struct oic_panel oic_panel_t;
/* Prépare tous les écrans de cette taille : leurs courbes avancent même quand un autre est montré. NULL : aucun ne
 * convient, ou plus de mémoire. */
oic_panel_t *oic_panel_new(const oic_plugin_t *plugin, uint16_t width, uint16_t height, const oic_screen_t *screens, size_t count);
void oic_panel_free(oic_panel_t *panel);
/* Relit, dessine, envoie. Faux : la dalle n'a pas tout reçu ; tout repartira au prochain appel. */
bool oic_panel_tick(oic_panel_t *panel, const oic_display_t *display, uint32_t now_ms);
/* Ce que la dalle montre, mêmes octets que oic_view_render ; noir si elle est éteinte. */
void oic_panel_copy(const oic_panel_t *panel, uint8_t *rgb565_be);

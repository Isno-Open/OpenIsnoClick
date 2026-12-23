#pragma once
/* Une dalle : elle montre une des vues, et n'envoie que ce qui change. Unité pure : la dalle est vue par la colle de sa
 * Click (window, pixels, brightness). */
#include "oic_view.h"

typedef struct oic_panel oic_panel_t;
/* Prépare tous les écrans de cette taille : leurs courbes avancent même quand un autre est montré. NULL : aucun ne
 * convient, ou plus de mémoire. */
oic_panel_t *oic_panel_new(const oic_plugin_t *plugin, uint16_t width, uint16_t height, const oic_screen_t *screens, size_t count);
void oic_panel_free(oic_panel_t *panel);
/* Relit toutes les vues, dessine celle-ci à cette luminosité (0 : dalle éteinte), envoie. Faux : la dalle n'a pas tout reçu ; tout repartira au prochain appel. */
bool oic_panel_tick(oic_panel_t *panel, oic_source_t source, const char *name, uint8_t brightness, uint32_t now_ms);
/* Ce que la dalle montre, mêmes octets que oic_view_render ; noir si elle est éteinte. */
void oic_panel_copy(const oic_panel_t *panel, uint8_t *rgb565_be);

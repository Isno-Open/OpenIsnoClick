#pragma once
/* Le moteur d'écran : dessine ce qu'un fichier YAML décrit (tools/gen_screen.py), à partir des entités du firmware.
 * Unité pure : ni matériel, ni bibliothèque du firmware. Elle vit dans le pilote de l'écran (oic_display.c), et se
 * compile aussi sur PC et pour un navigateur.
 *
 * Deux temps. oic_view_update relit les entités et fige ce qui sera montré ; oic_view_render en calcule les points, une
 * bande à la fois : l'image entière n'est jamais en mémoire, et toutes les bandes montrent le même instant. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oic_plugin.h"

#define OIC_ICON_SIDE     8
/* Le rythme auquel l'hôte appelle oic_view_update. Une courbe n'avance pas plus vite. */
#define OIC_VIEW_TICK_MS  OIC_SHOW_MS

/* --- Un écran, engendré : tout est en flash ------------------------------------------------------------------ */

typedef enum { OIC_WIDGET_TEXT, OIC_WIDGET_GRAPH, OIC_WIDGET_GAUGE, OIC_WIDGET_BAR, OIC_WIDGET_SHUTTER, OIC_WIDGET_ICON, OIC_WIDGET_BOX } oic_widget_type_t;
typedef enum { OIC_ALIGN_LEFT, OIC_ALIGN_CENTER, OIC_ALIGN_RIGHT } oic_align_t;

/* Les mots, jamais des rangs : un firmware qui ajoute un état à une liste ne décale rien ici. */
typedef struct { const char *word, *shown; } oic_word_t;
/* Du texte fixe, puis la valeur d'une entité (NULL : rien d'autre). */
typedef struct {
    const char *text, *entity;
    oic_kind_t kind;
    uint8_t precision;
    const oic_word_t *words; uint8_t words_count;   /* ce qu'on écrit à la place d'un mot */
} oic_part_t;
/* Vraie si l'entité vaut un de ces mots, tombe dans une de ces plages (bornes comprises), ou n'a pas de valeur quand la
 * liste des mots contient NULL. */
typedef struct { float low, high; } oic_range_t;
typedef struct { const char *entity; const char *const *values; uint8_t values_count; const oic_range_t *ranges; uint8_t ranges_count; } oic_rule_t;
typedef struct { const char *entity; uint16_t color; } oic_tint_t;   /* une couleur RGB565, tant que l'entité est vraie */

typedef struct {
    oic_widget_type_t type;
    oic_align_t align;            /* texte : ce que désigne x, son début, son milieu ou sa fin */
    uint16_t x, y, w, h;          /* texte : w est la largeur permise, 0 pour toute la place */
    uint8_t scale;
    uint16_t color;               /* RGB565 */
    float low, high;
    uint32_t column_ms;           /* courbe : le temps que montre un point de large */
    const char *entity, *empty;   /* empty : le texte entier quand une valeur manque */
    const uint8_t *icon;          /* OIC_ICON_SIDE rangées, bit fort à gauche */
    const oic_part_t *parts; uint8_t parts_count;
    const oic_rule_t *when; uint8_t when_count;           /* montré si toutes sont vraies */
    const oic_tint_t *color_if; uint8_t color_if_count;   /* la première vraie l'emporte */
} oic_widget_t;

typedef struct {
    const char *name;
    uint16_t width, height;
    const oic_widget_t *widgets;
    size_t count;
} oic_screen_t;

/* --- Le dessiner ---------------------------------------------------------------------------------------------- */

/* La mémoire, à zéro : celle du firmware dans un pilote (oic_display.c), celle du système ailleurs. */
void *oic_alloc(size_t size);
void oic_release(void *memory);

/* Toutes vraies ? Aucune règle : oui. */
bool oic_rules_hold(const oic_rule_t *rules, uint8_t count, oic_source_t source);
/* La valeur, si elle existe et si c'est un nombre fini. */
bool oic_read(oic_source_t source, const char *entity, oic_value_t *out);

typedef struct oic_view oic_view_t;
/* Un écran prêt à servir, courbes vides. À libérer par oic_release ; NULL sans mémoire. */
oic_view_t *oic_view_new(const oic_screen_t *screen);
/* Relit tout. Une vue qui n'est pas à l'écran peut continuer d'être relue : ses courbes n'auront pas de trou. */
void oic_view_update(oic_view_t *view, oic_source_t source, uint32_t now_ms);
/* Les rangées y à y + rows - 1, en RGB565 gros-boutiste : 2 x largeur x rows octets. */
void oic_view_render(const oic_view_t *view, uint16_t y, uint16_t rows, uint8_t *rgb565_be);

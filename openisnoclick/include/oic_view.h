#pragma once
/* Le moteur d'écran : dessine ce qu'un fichier YAML décrit (tools/gen_screen.py), à partir des entités du firmware.
 * Unité pure : ni matériel, ni ESP-IDF. Elle se compile aussi sur PC et pour un navigateur.
 *
 * Deux temps. oic_view_update relit les entités et fige ce qui sera montré ; oic_view_render en calcule les points, une
 * bande à la fois : l'image entière n'est jamais en mémoire, et toutes les bandes montrent le même instant. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oic_types.h"

#define OIC_ICON_SIDE     8
#define OIC_VIEW_TEXT_MAX 64
/* Le rythme auquel l'hôte appelle oic_view_update. Une courbe n'avance pas plus vite. */
#define OIC_VIEW_TICK_MS  500

/* --- Un écran, engendré : tout est en flash ------------------------------------------------------------------ */

typedef enum { OIC_WIDGET_TEXT, OIC_WIDGET_GRAPH, OIC_WIDGET_GAUGE, OIC_WIDGET_BAR, OIC_WIDGET_SHUTTER, OIC_WIDGET_ICON, OIC_WIDGET_BOX } oic_widget_type_t;
typedef enum { OIC_ALIGN_LEFT, OIC_ALIGN_CENTER, OIC_ALIGN_RIGHT } oic_align_t;

/* Du texte fixe, puis la valeur d'une entité (NULL : rien d'autre). words : le mot de chaque rang (enum, binaire). */
typedef struct {
    const char *text, *entity;
    oic_kind_t kind;
    uint8_t precision, words_count;
    const char *const *words;
} oic_part_t;
/* when : le rang attendu. color_if : la couleur, RGB565, si l'entité est vraie. */
typedef struct { const char *entity; uint16_t value; } oic_rule_t;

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
    const oic_rule_t *color_if; uint8_t color_if_count;   /* la première vraie l'emporte */
} oic_widget_t;

typedef struct {
    const char *name;
    uint16_t width, height;
    const oic_widget_t *widgets;
    size_t count;
} oic_screen_t;

/* Les écrans du firmware (OIC_SCREENS, dans CMakeLists.txt). */
extern const oic_screen_t OIC_SCREENS[];
extern const size_t OIC_SCREEN_COUNT;

/* --- Le dessiner ---------------------------------------------------------------------------------------------- */

/* La valeur d'une entité. Nombre : tel quel. Enum : le rang dans ses `values`. Binaire : 0 ou 1. Texte et date : `text`,
 * en UTF-8 (une date, comme le firmware veut la dire : « 14:32 », « il y a 3 min »). */
typedef struct { float number; char text[OIC_VIEW_TEXT_MAX]; } oic_value_t;
/* Faux : pas de valeur en ce moment. `out` arrive vide. */
typedef bool (*oic_source_t)(const char *entity, oic_value_t *out, void *ctx);

typedef struct oic_view oic_view_t;
/* Un écran prêt à servir, courbes vides. À libérer par free ; NULL sans mémoire. */
oic_view_t *oic_view_new(const oic_screen_t *screen);
/* Relit tout. Une vue qui n'est pas à l'écran peut continuer d'être relue : ses courbes n'auront pas de trou. */
void oic_view_update(oic_view_t *view, oic_source_t source, void *ctx, uint32_t now_ms);
/* Les rangées y à y + rows - 1, en RGB565 gros-boutiste : 2 x largeur x rows octets. */
void oic_view_render(const oic_view_t *view, uint16_t y, uint16_t rows, uint8_t *rgb565_be);

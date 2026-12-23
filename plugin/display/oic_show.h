#pragma once
/* Quelle vue montrer, et quand la dalle s'éteint : lu dans screens/<firmware>/display.yaml. Unité pure. */
#include "oic_view.h"

/* Le tour d'une vue : tant que `when` est vrai, ou qu'une des entités de `changed` vient de changer, et for_ms après.
 * Ni l'un ni l'autre : toujours. */
typedef struct {
    const char *screen;
    const oic_rule_t *when; uint8_t when_count;
    const char *const *changed; uint8_t changed_count;
    uint32_t for_ms;
} oic_turn_t;
/* Ce qu'un écran montre d'un firmware. */
typedef struct {
    const char *firmware;
    const oic_screen_t *screens; size_t count;
    const oic_turn_t *turns; uint8_t turns_count;          /* le premier qui a son tour */
    /* Un OLED garde la trace d'une image fixe : vif bright_ms après un changement, puis `dim` %, éteint après off_ms. */
    const char *const *wake; uint8_t wake_count;
    uint32_t bright_ms, off_ms;
    uint8_t dim;
    const oic_rule_t *bright; uint8_t bright_count;        /* vif tant que c'est vrai ; aucune règle : sans effet */
    const oic_rule_t *lit; uint8_t lit_count;              /* jamais éteint tant que c'est vrai */
} oic_show_t;

/* Engendré par tools/gen_screen.py : un par firmware connu. */
extern const oic_show_t OIC_SHOWS[];
extern const size_t OIC_SHOW_COUNT;

typedef struct oic_choice oic_choice_t;
oic_choice_t *oic_choice_new(const oic_show_t *show);   /* à libérer par oic_release ; NULL sans mémoire */
/* La vue à montrer (NULL : aucune) et sa luminosité. */
const char *oic_choose(oic_choice_t *choice, oic_source_t source, uint32_t now_ms, uint8_t *brightness);

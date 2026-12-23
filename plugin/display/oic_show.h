#pragma once
/* Quelle vue montrer, et quand la dalle s'éteint : lu dans `show` de chaque vue, et dans
 * `sleep` de screens/<firmware>/display.yaml. Unité pure. */
#include "oic_view.h"

/* Le tour d'une vue : tant que `when` est vrai, ou qu'une des entités de `changed` vient de changer, et for_ms après.
 * Ni l'un ni l'autre : toujours. */
/* Les réglages de tout écran, communs à toutes ses vues (« settings » de schema/screen.yaml, même ordre). */
typedef enum {
    OIC_SETTING_LIGHT,       /* la luminosité vive, en % ; 0 : éteint, quoi qu'il arrive */
    OIC_SETTING_DIM_AFTER,   /* en minutes ; 0 : jamais */
    OIC_SETTING_DIM,         /* la luminosité atténuée, en % ; jamais plus que la vive */
    OIC_SETTING_OFF_AFTER,   /* en minutes ; 0 : jamais */
    OIC_SETTING_COUNT
} oic_setting_t;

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
    /* Un OLED garde la trace d'une image fixe : vif un moment après un changement, puis atténué, puis éteint. */
    const char *const *wake; uint8_t wake_count;
    float defaults[OIC_SETTING_COUNT];                                    /* oic_setting_t : ce que vaut chaque réglage au départ */
    const oic_rule_t *bright; uint8_t bright_count;        /* vif tant que c'est vrai ; aucune règle : sans effet */
    const oic_rule_t *lit; uint8_t lit_count;              /* jamais éteint tant que c'est vrai */
} oic_show_t;

/* Engendré par tools/gen_screen.py : un par firmware connu. */
extern const oic_show_t OIC_SHOWS[];
extern const size_t OIC_SHOW_COUNT;

typedef struct oic_choice oic_choice_t;
oic_choice_t *oic_choice_new(const oic_show_t *show);   /* à libérer par oic_release ; NULL sans mémoire */
/* Vive à nouveau : l'utilisateur vient de changer un réglage, il doit en voir l'effet. */
void oic_wake(oic_choice_t *choice);
/* La vue à montrer (NULL : aucune) et sa luminosité. */
const char *oic_choose(oic_choice_t *choice, oic_source_t source, const float settings[OIC_SETTING_COUNT], uint32_t now_ms, uint8_t *brightness);

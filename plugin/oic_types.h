#pragma once
/* Ce qu'une Click et un firmware disent de leurs mesures. Partagé par les pilotes, qui portent leur déclaration, et
 * par les firmwares, qui la lisent : une Click nouvelle ne demande pas de nouveau firmware. */
#include <stddef.h>
#include <stdint.h>

typedef enum { OIC_KIND_NUMBER, OIC_KIND_TEXT, OIC_KIND_ENUM, OIC_KIND_BINARY, OIC_KIND_TIMESTAMP } oic_kind_t;

typedef struct {
    const char *name;           /* un nom à {…} est un modèle, rempli à l'exécution */
    uint32_t kind;              /* oic_kind_t */
    const char *device_class;   /* Home Assistant ; "" = aucune */
    const char *unit;
    const char *state_class;    /* Home Assistant ; "" = aucun */
    uint8_t precision;
    uint8_t diagnostic;         /* 1 : entité de diagnostic, à ranger à part */
    uint8_t value_count;
    const char *const *values;  /* OIC_KIND_ENUM : la valeur courante est un rang dans cette liste */
    const char *label_fr, *label_en;
} oic_entity_t;

typedef struct {
    const char *id, *name, *mpn, *compatible;
    uint8_t i2c_address;          /* 0 : pas sur l'I2C */
    uint8_t id_register;          /* la signature : registre lu, bits retenus, valeur attendue */
    uint16_t id_mask, id_value;   /* id_mask 0 : la Click ne se reconnaît pas seule, elle se choisit */
    uint16_t period_s;
    uint16_t width, height;       /* un écran ; 0 : un capteur */
    const oic_entity_t *entities;
    size_t entity_count;
} oic_click_t;

#pragma once
/* Un pilote de puce, vu par OpenIsnoClick. Il ne connaît ni la carte hôte, ni ESP-IDF : le bus et l'attente lui
 * sont donnés. Il s'éprouve donc sur le poste, avec une puce simulée (test/driver). */
#include <stdbool.h>
#include <stdint.h>

/* Le bus I2C, déjà adressé à la puce. Les registres sont sur 16 bits, octet de poids faible en premier. */
typedef struct {
    bool (*read16)(void *ctx, uint8_t reg, uint16_t *value);
    bool (*write16)(void *ctx, uint8_t reg, uint16_t value);
    void (*delay_ms)(void *ctx, uint32_t ms);
    void *ctx;
} oic_i2c_t;

/* Mesures qu'un pilote rend au plus en une lecture. */
#define OIC_VALUES_MAX 8

typedef struct {
    const char *compatible;   /* la puce, telle que clicks/<id>.yaml la nomme */
    /* Reconnaît et règle la puce. Faux : absente, ou ce n'est pas elle. */
    bool (*start)(const oic_i2c_t *bus);
    /* Remplit values dans l'ordre des `provides` de la déclaration. Faux : lecture ratée, rien à publier. */
    bool (*read)(const oic_i2c_t *bus, float *values);
    void (*stop)(const oic_i2c_t *bus);
} oic_driver_t;

/* Le pilote de cette puce, ou NULL. */
const oic_driver_t *oic_driver_find(const char *compatible);

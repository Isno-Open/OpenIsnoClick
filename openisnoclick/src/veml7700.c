/* VEML7700 de Vishay : lumière ambiante, de moins d'un lux au plein soleil.
 *
 * Pourquoi pas le pilote d'esp-idf-lib (1.0.9), comme le prévoyait la spécification. Relu le 2026-12-22 :
 *  - il compte 0,0036 lx par pas ; la fiche (84286, rév. 1.8 du 28/11/2024) dit 0,0042, soit 14 % de moins ;
 *  - il n'applique pas la correction que Vishay demande au-dessus de 1000 lx ;
 *  - il garde le réglage qu'on lui donne : saturé au soleil, ou aveugle le soir.
 *
 * Ce qui suit vient de la note d'application 84323 (06/03/2025) : table des résolutions, polynôme de
 * correction, et recherche du réglage (partir du gain 1/8 à 100 ms ; 100 pas ou moins : plus sensible). */
#include "veml7700.h"

#include <stddef.h>

enum { REG_CONFIG = 0x00, REG_POWER_SAVING = 0x03, REG_LIGHT = 0x04, REG_ID = 0x07 };
#define DEVICE_ID          0xC481   /* 81h : la puce ; C4h : adresse 0x10. Aussi dans clicks/veml7700-click.yaml. */
#define CONFIG_SHUTDOWN    0x0001
#define CLOCK_TOLERANCE_PCT 30     /* durée d'intégration : +/- 30 % (note 84323, page 4) */
#define WAKE_MS            5        /* 2,5 ms au moins après le réveil */

/* Un pas de plus en sensibilité double la résolution : tout se déduit de la plus fine. */
#define FINEST_LUX_PER_COUNT 0.0042f   /* gain 2, 800 ms */

/* Trop peu de pas : lecture grossière, on gagne en sensibilité (seuil de la note). Trop : on s'éloigne de la
 * saturation (65535) ; ce second seuil est un choix, assez loin du premier pour ne jamais osciller. */
#define COUNTS_LOW   100
#define COUNTS_HIGH  10000

typedef struct {
    uint16_t config;       /* gain (bits 12:11) et durée d'intégration (bits 9:6) */
    uint16_t factor;       /* résolution, en multiples de la plus fine */
    uint16_t integration_ms;
    uint8_t corrected;     /* gains 1/8 et 1/4 : le polynôme s'applique */
} step_t;

#define GAIN_1    (0u << 11)
#define GAIN_2    (1u << 11)
#define GAIN_1_8  (2u << 11)
#define GAIN_1_4  (3u << 11)
#define IT_25     (0xCu << 6)
#define IT_50     (0x8u << 6)
#define IT_100    (0x0u << 6)
#define IT_200    (0x1u << 6)
#define IT_400    (0x2u << 6)
#define IT_800    (0x3u << 6)

static const step_t STEPS[] = {
    { GAIN_1_8 | IT_25,  512, 25,  1 },
    { GAIN_1_8 | IT_50,  256, 50,  1 },
    { GAIN_1_8 | IT_100, 128, 100, 1 },   /* départ */
    { GAIN_1_4 | IT_100, 64,  100, 1 },
    { GAIN_1   | IT_100, 16,  100, 0 },
    { GAIN_2   | IT_100, 8,   100, 0 },
    { GAIN_2   | IT_200, 4,   200, 0 },
    { GAIN_2   | IT_400, 2,   400, 0 },
    { GAIN_2   | IT_800, 1,   800, 0 },
};
#define STEP_COUNT ((int)(sizeof STEPS / sizeof STEPS[0]))
#define STEP_START 2

static int s_step = STEP_START;

int veml7700_step_count(void) { return STEP_COUNT; }

int veml7700_next_step(int step, uint16_t counts) {
    if (counts <= COUNTS_LOW && step < STEP_COUNT - 1) return step + 1;
    if (counts > COUNTS_HIGH && step > 0) return step - 1;
    return step;
}

float veml7700_lux(int step, uint16_t counts) {
    double x = (double)counts * STEPS[step].factor * FINEST_LUX_PER_COUNT;
    if (STEPS[step].corrected) x = (((6.0135e-13 * x - 9.3924e-9) * x + 8.1488e-5) * x + 1.0023) * x;
    return x > VEML7700_LUX_MAX ? VEML7700_LUX_MAX : (float)x;
}

static bool configure(const oic_i2c_t *bus, int step) {
    /* La mesure en cours finit avec l'ancien réglage : on arrête la puce, puis on la relance. */
    if (!bus->write16(bus->ctx, REG_CONFIG, STEPS[step].config | CONFIG_SHUTDOWN)) return false;
    if (!bus->write16(bus->ctx, REG_CONFIG, STEPS[step].config)) return false;
    /* Une intégration entière à l'horloge la plus lente. Plus tôt, la puce rend la mesure PRÉCÉDENTE. */
    bus->delay_ms(bus->ctx, WAKE_MS + STEPS[step].integration_ms * (100u + CLOCK_TOLERANCE_PCT) / 100u);
    return true;
}

static bool start(const oic_i2c_t *bus) {
    uint16_t id = 0;
    if (!bus->read16(bus->ctx, REG_ID, &id) || id != DEVICE_ID) return false;
    s_step = STEP_START;
    return bus->write16(bus->ctx, REG_POWER_SAVING, 0);
}

static bool read_light(const oic_i2c_t *bus, float *values) {
    uint16_t counts = 0;
    /* Au plus un passage par réglage : une lumière qui change pendant la recherche ne la rend pas infinie. */
    for (int tries = 0; tries < STEP_COUNT; tries++) {
        if (!configure(bus, s_step) || !bus->read16(bus->ctx, REG_LIGHT, &counts)) return false;
        int next = veml7700_next_step(s_step, counts);
        if (next == s_step) break;
        if (tries < STEP_COUNT - 1) s_step = next;   /* sinon `counts` serait lu avec un autre réglage */
    }
    values[0] = veml7700_lux(s_step, counts);
    /* Entre deux lectures, la puce dort. */
    return bus->write16(bus->ctx, REG_CONFIG, STEPS[s_step].config | CONFIG_SHUTDOWN);
}

static void stop(const oic_i2c_t *bus) { bus->write16(bus->ctx, REG_CONFIG, CONFIG_SHUTDOWN); }

const oic_driver_t VEML7700_DRIVER = { VEML7700_COMPATIBLE, start, read_light, stop };

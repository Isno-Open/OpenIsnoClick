/* Ambient 6 Click : la lumière, de moins d'un lux au plein soleil.
 *
 * Le pilote officiel de MikroE parle à la puce ; il n'est pas modifié. Ce qui est ajouté ici, parce qu'il ne le fait
 * pas (relu le 2026-12-22, commit dans la déclaration) :
 *  - ses lux partent d'une ancienne résolution : 0,0576 lx par pas au gain 1 à 100 ms, où la note Vishay 84323 du
 *    06/03/2025 dit 0,0672, soit 14 % de moins. On lit donc ses pas bruts, et on calcule les lux nous-mêmes ;
 *  - il garde le réglage qu'on lui donne : saturé au soleil, ou aveugle le soir. On cherche le bon ;
 *  - il ignore les erreurs du bus : mikrosdk_failed() les rattrape.
 * La table, le polynôme et la recherche du réglage viennent de la note 84323. */
#include "ambient6.h"
#include "ambient6_lux.h"

#define REG_ID     0x07
#define DEVICE_ID  0xC481   /* 81h : la puce ; C4h : adresse 0x10. Aussi dans ambient6-click.yaml. */
#define CLOCK_TOLERANCE_PCT 30     /* durée d'intégration : +/- 30 % (note 84323, page 4) */
#define WAKE_MS    5               /* 2,5 ms au moins après le réveil */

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

static const step_t STEPS[] = {
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X1_8) | (AMBIENT6_CFG_ALS_TIME_SETTING_25MS),  512, 25,  1 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X1_8) | (AMBIENT6_CFG_ALS_TIME_SETTING_50MS),  256, 50,  1 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X1_8) | (AMBIENT6_CFG_ALS_TIME_SETTING_100MS), 128, 100, 1 },   /* départ */
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X1_4) | (AMBIENT6_CFG_ALS_TIME_SETTING_100MS), 64,  100, 1 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X1) | (AMBIENT6_CFG_ALS_TIME_SETTING_100MS), 16,  100, 0 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X2) | (AMBIENT6_CFG_ALS_TIME_SETTING_100MS), 8,   100, 0 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X2) | (AMBIENT6_CFG_ALS_TIME_SETTING_200MS), 4,   200, 0 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X2) | (AMBIENT6_CFG_ALS_TIME_SETTING_400MS), 2,   400, 0 },
    { (AMBIENT6_CFG_ALS_SENSITIVITY_X2) | (AMBIENT6_CFG_ALS_TIME_SETTING_800MS), 1,   800, 0 },
};
#define STEP_COUNT ((int)(sizeof STEPS / sizeof STEPS[0]))
#define STEP_START 2

static ambient6_t s_click;
static int s_step = STEP_START;

int ambient6_step_count(void) { return STEP_COUNT; }

int ambient6_next_step(int step, uint16_t counts) {
    if (counts <= COUNTS_LOW && step < STEP_COUNT - 1) return step + 1;
    if (counts > COUNTS_HIGH && step > 0) return step - 1;
    return step;
}

float ambient6_lux(int step, uint16_t counts) {
    double x = (double)counts * STEPS[step].factor * FINEST_LUX_PER_COUNT;
    if (STEPS[step].corrected) x = (((6.0135e-13 * x - 9.3924e-9) * x + 8.1488e-5) * x + 1.0023) * x;
    return x > AMBIENT6_LUX_MAX ? AMBIENT6_LUX_MAX : (float)x;
}

static void sleep_chip(void) { ambient6_settings(&s_click, STEPS[s_step].config | AMBIENT6_CFG_ALS_SHUT_DOWN); }

static void configure(int step) {
    /* La mesure en cours finit avec l'ancien réglage : on arrête la puce, puis on la relance. */
    ambient6_settings(&s_click, STEPS[step].config | AMBIENT6_CFG_ALS_SHUT_DOWN);
    ambient6_settings(&s_click, STEPS[step].config);
    /* Une intégration entière à l'horloge la plus lente. Plus tôt, la puce rend la mesure PRÉCÉDENTE. */
    Delay_ms(WAKE_MS + STEPS[step].integration_ms * (100u + CLOCK_TOLERANCE_PCT) / 100u);
}

static bool start(void) {
    ambient6_cfg_t cfg;
    uint8_t id[2] = { 0, 0 };
    uint8_t power_saving[2] = { 0, 0 };
    ambient6_cfg_setup(&cfg);
    AMBIENT6_MAP_MIKROBUS(cfg, 1);
    mikrosdk_failed();   /* un échec d'avant ne compte pas */
    if (ambient6_init(&s_click, &cfg) != AMBIENT6_OK) return false;
    ambient6_generic_read(&s_click, REG_ID, id, sizeof id);
    if (mikrosdk_failed() || (id[0] | id[1] << 8) != DEVICE_ID) return false;
    s_step = STEP_START;
    ambient6_generic_write(&s_click, AMBIENT6_CMD_MODE_SETTINGS, power_saving, sizeof power_saving);
    return !mikrosdk_failed();
}

static bool read_light(float *values) {
    uint16_t counts = 0;
    /* Au plus un passage par réglage : une lumière qui change pendant la recherche ne la rend pas infinie. */
    for (int tries = 0; tries < STEP_COUNT; tries++) {
        configure(s_step);
        counts = ambient6_get_ambient_data(&s_click);
        if (mikrosdk_failed()) return false;
        int next = ambient6_next_step(s_step, counts);
        if (next == s_step) break;
        if (tries < STEP_COUNT - 1) s_step = next;   /* sinon `counts` serait lu avec un autre réglage */
    }
    values[0] = ambient6_lux(s_step, counts);
    sleep_chip();   /* entre deux lectures, la puce dort */
    return !mikrosdk_failed();
}

static void stop(void) { sleep_chip(); }

static const oic_plugin_t PLUGIN = { .kind = OIC_KIND_SENSOR, .start = start, .stop = stop, .read = read_light };

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host) {
    mikrosdk_begin(host);
    return &PLUGIN;
}

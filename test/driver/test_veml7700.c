/* Le pilote du VEML7700 face à une puce simulée : on éclaire, on lit, on compare. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "oic.h"
#include "veml7700.h"

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* La puce : son ID, sa configuration, et la lumière « brute » (avant correction) qui l'éclaire. */
typedef struct { uint16_t id, config; double raw_lux; uint32_t awake_ms; int fail_after, calls, reads; int flicker; } chip_t;

static double resolution(uint16_t config) {
    static const double GAIN[] = { 2, 1, 16, 8 };   /* bits 12:11 : gain 1, 2, 1/8, 1/4 */
    int it = (config >> 6) & 0xF;
    double t = it == 0xC ? 32 : it == 0x8 ? 16 : 8 >> it;
    return 0.0042 * GAIN[(config >> 11) & 3] * t;
}
static double integration_ms(uint16_t config) {
    int it = (config >> 6) & 0xF;
    return it == 0xC ? 25 : it == 0x8 ? 50 : 100 << it;
}
static bool rd(void *ctx, uint8_t reg, uint16_t *v) {
    chip_t *c = ctx;
    if (c->fail_after >= 0 && c->calls++ >= c->fail_after) return false;
    if (reg == 0x07) { *v = c->id; return true; }
    if (reg != 0x04) return false;
    c->reads++;
    CHECK(!(c->config & 1), "lecture d'une puce endormie");
    /* La puce la plus lente que la note permet : 30 % de plus, et 2,5 ms de réveil. */
    double needed = integration_ms(c->config) * 1.3 + 2.5;
    CHECK(c->awake_ms >= needed, "lue après %u ms, il en faut %.1f", (unsigned)c->awake_ms, needed);
    if (c->flicker) c->raw_lux = c->reads % 2 ? 0.0 : 100000.0;
    double n = c->raw_lux / resolution(c->config);
    *v = n > 65535 ? 65535 : (uint16_t)n;
    return true;
}
static bool wr(void *ctx, uint8_t reg, uint16_t v) {
    chip_t *c = ctx;
    if (c->fail_after >= 0 && c->calls++ >= c->fail_after) return false;
    if (reg == 0x00) { c->config = v; c->awake_ms = 0; }
    return true;
}
static void wait_ms(void *ctx, uint32_t ms) { ((chip_t *)ctx)->awake_ms += ms; }

static double corrected(double x) { return 6.0135e-13 * pow(x, 4) - 9.3924e-9 * pow(x, 3) + 8.1488e-5 * x * x + 1.0023 * x; }

int main(void) {
    /* L'exemple chiffré de la note 84323 : 5581 pas, gain 1/4, 100 ms, 1658 lx. */
    CHECK(fabsf(veml7700_lux(3, 5581) - 1658) < 2, "exemple de Vishay : %.1f lx", veml7700_lux(3, 5581));
    /* Les maxima de sa table, sans correction : 4404 lx (gain 1, 100 ms), 275 lx (gain 2, 800 ms). */
    CHECK(fabsf(veml7700_lux(4, 65535) - 4404) < 1, "%.1f", veml7700_lux(4, 65535));
    CHECK(fabsf(veml7700_lux(8, 65535) - 275.2f) < 0.5f, "%.1f", veml7700_lux(8, 65535));
    CHECK(veml7700_lux(0, 65535) == VEML7700_LUX_MAX, "borné à la plage de la puce");
    for (int s = 0; s < veml7700_step_count(); s++)
        for (int n = 1; n < 65536; n += 97) CHECK(veml7700_lux(s, n) >= veml7700_lux(s, n - 1), "réglage %d : non croissant", s);

    const oic_driver_t *d = oic_driver_find(OIC_CLICKS[0].compatible);
    CHECK(d == &VEML7700_DRIVER, "pilote introuvable pour la Click déclarée");
    CHECK(oic_driver_find("vishay,absent") == NULL, "pilote inventé");

    static const double LIGHTS[] = { 0, 0.05, 1, 12, 80, 400, 1500, 8000, 20000, 1500, 3, 0.05, 20000 };
    chip_t chip = { .id = 0xC481, .fail_after = -1 };
    oic_i2c_t bus = { rd, wr, wait_ms, &chip };
    float v[OIC_VALUES_MAX];
    CHECK(d->start(&bus), "puce présente refusée");
    for (size_t i = 0; i < sizeof LIGHTS / sizeof LIGHTS[0]; i++) {
        chip.raw_lux = LIGHTS[i];
        CHECK(d->read(&bus, v), "lecture ratée");
        /* Correction ou non selon le réglage retenu : l'écart admis couvre les deux, et un pas de lecture. */
        double lo = LIGHTS[i], hi = corrected(LIGHTS[i]);
        CHECK(v[0] >= lo * 0.97 - 0.005 && v[0] <= hi * 1.03 + 0.005, "%.2f lx bruts : lu %.2f", LIGHTS[i], v[0]);
        if (LIGHTS[i] >= 1500) CHECK(fabs(v[0] - hi) < hi * 0.02, "%.0f lx bruts sans correction : %.0f", LIGHTS[i], v[0]);
        CHECK(chip.config & 1, "la puce ne dort pas entre deux lectures");
    }
    /* Une lumière stable se lit du premier coup, avec le réglage gardé. */
    chip.reads = 0; d->read(&bus, v);
    CHECK(chip.reads == 1, "%d lectures pour une lumière stable", chip.reads);
    /* Une lumière qui clignote ne bloque pas la recherche. */
    chip.flicker = 1; chip.reads = 0; d->read(&bus, v); chip.flicker = 0;
    CHECK(chip.reads <= veml7700_step_count(), "%d lectures", chip.reads);
    /* Une panne du bus, à n'importe quel moment, se dit : jamais une valeur inventée. */
    for (int k = 0; k < 3; k++) {
        chip.calls = 0; chip.fail_after = k;
        CHECK(!d->read(&bus, v), "panne au %de accès non signalée", k + 1);
    }
    chip.fail_after = 0; chip.calls = 0; CHECK(!d->start(&bus), "bus muet accepté");
    chip.fail_after = -1; chip.id = 0xD481; CHECK(!d->start(&bus), "une autre puce acceptée");
    if (!s_fail) puts("pilote VEML7700 : OK");
    return s_fail;
}

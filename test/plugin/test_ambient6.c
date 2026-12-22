/* L'Ambient 6 (colle et pilote officiel de MikroE) face à une puce simulée : on éclaire, on lit, on compare. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ambient6_lux.h"
#include "oic_plugin.h"

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host);

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* La puce : son ID, sa configuration, et la lumière « brute » (avant correction) qui l'éclaire. */
typedef struct { uint16_t id, config; double raw_lux; uint32_t awake_us; int fail_after, calls, reads; int flicker; } chip_t;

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
static chip_t chip = { .id = 0xC481, .fail_after = -1 };
static uint16_t reg_read(chip_t *c, uint8_t reg) {
    if (reg == 0x07) return c->id;
    CHECK(reg == 0x04, "registre %u lu", reg);
    c->reads++;
    CHECK(!(c->config & 1), "lecture d'une puce endormie");
    /* La puce la plus lente que la note permet : 30 % de plus, et 2,5 ms de réveil. */
    double needed = integration_ms(c->config) * 1.3 + 2.5;
    CHECK(c->awake_us >= needed * 1000, "lue après %u us, il faut %.1f ms", (unsigned)c->awake_us, needed);
    if (c->flicker) c->raw_lux = c->reads % 2 ? 0.0 : 100000.0;
    double n = c->raw_lux / resolution(c->config);
    return n > 65535 ? 65535 : (uint16_t)n;
}
static bool h_i2c(uint8_t address, const uint8_t *tx, size_t nt, uint8_t *rx, size_t nr) {
    CHECK(address == 0x10 && nt >= 1, "adresse 0x%02X, %u octets", address, (unsigned)nt);
    if (chip.fail_after >= 0 && chip.calls++ >= chip.fail_after) return false;
    if (nr == 2) { uint16_t v = reg_read(&chip, tx[0]); rx[0] = (uint8_t)v; rx[1] = (uint8_t)(v >> 8); return true; }
    CHECK(nt == 3 && nr == 0, "échange inattendu : %u octets écrits, %u lus", (unsigned)nt, (unsigned)nr);
    if (tx[0] == 0x00) { chip.config = (uint16_t)(tx[1] | tx[2] << 8); chip.awake_us = 0; }
    return true;
}
static void h_delay(uint32_t us) { chip.awake_us += us; }
static const oic_host_t HOST = { .abi = OIC_PLUGIN_ABI, .i2c = h_i2c, .delay_us = h_delay };

static double corrected(double x) { return 6.0135e-13 * pow(x, 4) - 9.3924e-9 * pow(x, 3) + 8.1488e-5 * x * x + 1.0023 * x; }

int main(void) {
    chip = (chip_t){ .id = 0xC481, .fail_after = -1 };   /* l'émulateur lance cet essai deux fois */
    /* L'exemple chiffré de la note 84323 : 5581 pas, gain 1/4, 100 ms, 1658 lx. */
    CHECK(fabsf(ambient6_lux(3, 5581) - 1658) < 2, "exemple de Vishay : %.1f lx", ambient6_lux(3, 5581));
    /* Les maxima de sa table, sans correction : 4404 lx (gain 1, 100 ms), 275 lx (gain 2, 800 ms). */
    CHECK(fabsf(ambient6_lux(4, 65535) - 4404) < 1, "%.1f", ambient6_lux(4, 65535));
    CHECK(fabsf(ambient6_lux(8, 65535) - 275.2f) < 0.5f, "%.1f", ambient6_lux(8, 65535));
    CHECK(ambient6_lux(0, 65535) == AMBIENT6_LUX_MAX, "borné à la plage de la puce");
    for (int s = 0; s < ambient6_step_count(); s++)
        for (int n = 1; n < 65536; n += 97) CHECK(ambient6_lux(s, n) >= ambient6_lux(s, n - 1), "réglage %d : non croissant", s);

    const oic_plugin_t *d = oic_plugin_entry(&HOST);
    CHECK(d->kind == OIC_KIND_SENSOR && !d->pixels, "pas un capteur");

    static const double LIGHTS[] = { 0, 0.05, 1, 12, 80, 400, 1500, 8000, 20000, 1500, 3, 0.05, 20000 };
    float v[1];
    CHECK(d->start(), "puce présente refusée");
    for (size_t i = 0; i < sizeof LIGHTS / sizeof LIGHTS[0]; i++) {
        chip.raw_lux = LIGHTS[i];
        CHECK(d->read(v), "lecture ratée");
        /* Correction ou non selon le réglage retenu : l'écart admis couvre les deux, et un pas de lecture. */
        double lo = LIGHTS[i], hi = corrected(LIGHTS[i]);
        CHECK(v[0] >= lo * 0.97 - 0.005 && v[0] <= hi * 1.03 + 0.005, "%.2f lx bruts : lu %.2f", LIGHTS[i], v[0]);
        if (LIGHTS[i] >= 1500) CHECK(fabs(v[0] - hi) < hi * 0.02, "%.0f lx bruts sans correction : %.0f", LIGHTS[i], v[0]);
        CHECK(chip.config & 1, "la puce ne dort pas entre deux lectures");
    }
    /* Une lumière stable se lit du premier coup, avec le réglage gardé. */
    chip.reads = 0; d->read(v);
    CHECK(chip.reads == 1, "%d lectures pour une lumière stable", chip.reads);
    /* Une lumière qui clignote ne bloque pas la recherche. */
    chip.flicker = 1; chip.reads = 0; d->read(v); chip.flicker = 0;
    CHECK(chip.reads <= ambient6_step_count(), "%d lectures", chip.reads);
    /* Une panne du bus, à n'importe quel moment, se dit : jamais une valeur inventée. */
    d->read(v); d->read(v);   /* lumière stable : deux réglages, une lecture, une mise en veille */
    for (int k = 0; k < 4; k++) {
        chip.calls = 0; chip.fail_after = k;
        CHECK(!d->read(v), "panne au %de accès non signalée", k + 1);
    }
    chip.fail_after = 0; chip.calls = 0; CHECK(!d->start(), "bus muet accepté");
    chip.fail_after = -1; chip.id = 0xD481; CHECK(!d->start(), "une autre puce acceptée");
    if (!s_fail) puts("Ambient 6 : OK");
    return s_fail;
}

/* L'essai commun des Click qui n'ont que leur YAML : ESSAY_* vient de la déclaration (tools/build_plugin.py).
 *
 * Il ne connaît pas la puce, donc il ne dit pas si une mesure est JUSTE : seule une vraie carte le dit. Il dit que le
 * pilote parle à la bonne adresse, qu'il se tait quand la carte est absente ou débranchée, qu'il ne se bloque pas,
 * et qu'il tient dans son rythme quoi que réponde le bus. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oic_plugin.h"

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host);

static const float RANGES[][2] = { ESSAY_RANGES };
static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC %s : ", ESSAY_ID); printf(__VA_ARGS__); puts(""); } } while (0)
#define MAX_CALLS 100000u
#define GUARD 4
#define SENTINEL -8.25e30f

enum { ZEROS, ONES, NOISE, ANSWERS };   /* ce que répond le bus */
static struct { int answer; bool dead; uint32_t calls, seed; uint64_t waited_us; bool cs; } bus;
static bool bus_strayed;

static uint8_t answer(void) {
    if (bus.answer != NOISE) return bus.answer == ONES ? 0xFF : 0;
    bus.seed = bus.seed * 1103515245u + 12345u;
    return (uint8_t)(bus.seed >> 16);
}
static void used(void) {
    if (++bus.calls > MAX_CALLS) { printf("ÉCHEC %s : le pilote attend sans fin une réponse de la puce\n", ESSAY_ID); fflush(stdout); abort(); }
}
static bool h_i2c(uint8_t address, const uint8_t *tx, size_t nt, uint8_t *rx, size_t nr) {
    (void)tx; (void)nt;
    used();
    int seen = address;   /* -1 dans la déclaration d'une puce SPI */
    if (seen != ESSAY_ADDRESS && !bus_strayed) {
        bus_strayed = true;   /* le dire une fois suffit */
        CHECK(false, "parle à l'adresse 0x%02X, la déclaration dit 0x%02X", address, (unsigned)ESSAY_ADDRESS);
    }
    if (bus.dead) { if (nr) memset(rx, 0xFF, nr); return false; }   /* un bus sans personne se lit à 1 */
    for (size_t i = 0; i < nr; i++) rx[i] = answer();
    return true;
}
static bool h_spi_setup(uint32_t hz, uint8_t mode) { CHECK(hz && mode < 4, "SPI à %u Hz, mode %u", (unsigned)hz, mode); return true; }
static bool h_spi(const uint8_t *tx, uint8_t *rx, size_t n) {
    (void)tx;
    used();
    CHECK(ESSAY_ADDRESS < 0, "parle en SPI, la déclaration dit I2C");
    CHECK(!bus.cs, "envoi sans sélectionner la puce");
    if (bus.dead) return false;
    for (size_t i = 0; rx && i < n; i++) rx[i] = answer();
    return true;
}
static void h_output(oic_pin_t pin, bool level) { if (pin == OIC_PIN_CS) bus.cs = level; }
static void h_input(oic_pin_t pin) { (void)pin; }
static bool h_read(oic_pin_t pin) { (void)pin; used(); return !bus.dead && (answer() & 1); }
static void h_delay(uint32_t us) { used(); bus.waited_us += us; }
static const oic_host_t HOST = { .abi = OIC_PLUGIN_ABI, .i2c = h_i2c, .spi_setup = h_spi_setup, .spi = h_spi, .pin_output = h_output,
                                 .pin_input = h_input, .pin_read = h_read, .delay_us = h_delay };

static bool read_checked(const oic_plugin_t *d) {
    float v[ESSAY_COUNT + GUARD];
    for (int i = 0; i < ESSAY_COUNT + GUARD; i++) v[i] = SENTINEL;
    bus.calls = 0;
    bus.waited_us = 0;
    bool ok = d->read(v);
    CHECK(bus.waited_us < ESSAY_PERIOD_S * 1000000ull, "une lecture attend %u ms, plus que son rythme", (unsigned)(bus.waited_us / 1000));
    for (int i = ESSAY_COUNT; i < ESSAY_COUNT + GUARD; i++) CHECK(v[i] == SENTINEL, "écrit plus de %d mesure(s)", ESSAY_COUNT);
    for (int i = 0; ok && i < ESSAY_COUNT; i++) {
        CHECK(v[i] != SENTINEL, "mesure %d pas rendue", i + 1);
        CHECK(v[i] >= RANGES[i][0] && v[i] <= RANGES[i][1], "mesure %d hors de sa plage : %g", i + 1, (double)v[i]);
    }
    return ok;
}

int main(void) {
    int values = 0;
    uint32_t calls = 0;
    memset(&bus, 0, sizeof bus);
    const oic_plugin_t *d = oic_plugin_entry(&HOST);
    CHECK(d->kind == OIC_KIND_SENSOR && d->start && d->stop && d->read, "pas un capteur");

    bus.dead = true;
    CHECK(!d->start() || !read_checked(d), "invente une mesure sans carte");

    for (int a = 0; a < ANSWERS; a++) {
        memset(&bus, 0, sizeof bus);
        bus.answer = a;
        bool started = d->start();   /* refuser une réponse absurde est permis */
        calls += bus.calls;
        bool believed = false;
        uint32_t seed = 0;
        for (int i = 0; started && i < 8; i++) {
            uint32_t before = bus.seed;
            if (read_checked(d)) { believed = true; seed = before; values++; }
            calls += bus.calls;
        }
        bus.dead = true;
        CHECK(!read_checked(d), "invente une mesure quand on débranche la carte");
        bus.dead = false;
        bus.seed = seed;   /* la même réponse que lors d'une lecture réussie */
        CHECK(!believed || read_checked(d), "ne repart pas quand la carte revient");
        d->stop();
    }
    CHECK(calls, "ne parle jamais à la puce");
    if (!s_fail) printf("%s : OK%s\n", ESSAY_ID, values ? "" : " (la puce simulée n'a jamais été crue : rien n'a été lu)");
    return s_fail;
}

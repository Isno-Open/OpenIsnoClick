/* L'essai commun des Click qui n'ont que leur YAML : ESSAY_* vient de la déclaration (tools/build_plugin.py).
 *
 * Il ne connaît pas la puce, donc il ne dit pas si une mesure est JUSTE : seule une vraie carte le dit. Il dit que le
 * pilote parle à la bonne adresse, qu'il se tait quand la carte est absente ou débranchée, qu'il ne se bloque pas,
 * et qu'il tient dans son rythme quoi que réponde le bus. Pour une carte qui commande : qu'elle démarre et s'arrête
 * éteinte, et que chaque ordre fait vraiment quelque chose de différent. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oic_plugin.h"

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host);

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC %s : ", ESSAY_ID); printf(__VA_ARGS__); puts(""); } } while (0)
#define MAX_CALLS 100000u
#define GUARD 4
#define SENTINEL -8.25e30f

enum { ZEROS, ONES, NOISE, ANSWERS };   /* ce que répond le bus */
/* `fail_at` : cet échange-là rate, et lui seul (1 pour le premier ; 0 : aucun). */
static struct { int answer; uint32_t fail_at, exchanges; bool dead; uint32_t calls, seed; uint64_t waited_us; bool cs; } bus;
static bool bus_strayed;
/* Le plus grand ordre de chaque entité : 1 (marche-arrêt), 100 (niveau), 0 (elle se lit). */
static const float ORDERS[ESSAY_COUNT] = { ESSAY_ORDERS };
/* Ce que la carte reçoit : tout, résumé en un nombre, et l'état de ses broches. */
static uint64_t trace;
#define SELECTS(pin) (ESSAY_SPI && (pin) == OIC_PIN_CS)   /* CS : la sélection d'une puce SPI ; une broche comme une autre sinon */
static uint32_t wired_calls;   /* échanges sur l'I2C ou le SPI, qui peuvent rater ; une broche, non */
/* Ce qui passe sur l'I2C ou le SPI, à la suite : c'est par là qu'une puce s'éteint. */
static uint8_t said[8192];
static size_t said_len;
static void say(const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n && said_len < sizeof said; i++) said[said_len++] = data[i];
}
typedef struct { bool level[OIC_PIN_COUNT]; uint32_t hz[OIC_PIN_COUNT]; float duty[OIC_PIN_COUNT]; } pins_t;
static pins_t pins;
static void note(const void *data, size_t n) {
    for (const uint8_t *b = data; n; n--, b++) trace = (trace ^ *b) * 1099511628211u;
}

static uint8_t answer(void) {
    if (bus.answer != NOISE) return bus.answer == ONES ? 0xFF : 0;
    bus.seed = bus.seed * 1103515245u + 12345u;
    return (uint8_t)(bus.seed >> 16);
}
static void used(void) {
    if (++bus.calls > MAX_CALLS) { printf("ÉCHEC %s : le pilote attend sans fin une réponse de la puce\n", ESSAY_ID); fflush(stdout); abort(); }
}
static bool h_i2c(uint8_t address, const uint8_t *tx, size_t nt, uint8_t *rx, size_t nr) {
    note(tx, nt);
    say(tx, nt);
    used();
    wired_calls++;
    int seen = address;   /* -1 dans la déclaration d'une puce SPI */
    if (seen != ESSAY_ADDRESS && !bus_strayed) {
        bus_strayed = true;   /* le dire une fois suffit */
        CHECK(false, "parle à l'adresse 0x%02X, la déclaration dit 0x%02X", address, (unsigned)ESSAY_ADDRESS);
    }
    if (bus.dead || ++bus.exchanges == bus.fail_at) { if (nr) memset(rx, 0xFF, nr); return false; }   /* un bus sans personne se lit à 1 */
    for (size_t i = 0; i < nr; i++) rx[i] = answer();
    return true;
}
static bool h_spi_setup(uint32_t hz, uint8_t mode) { CHECK(hz && mode < 4, "SPI à %u Hz, mode %u", (unsigned)hz, mode); return true; }
static bool h_spi(const uint8_t *tx, uint8_t *rx, size_t n) {
    note(tx, tx ? n : 0);
    say(tx, tx ? n : 0);
    used();
    wired_calls++;
    CHECK(ESSAY_ADDRESS < 0, "parle en SPI, la déclaration dit I2C");
    CHECK(!bus.cs, "envoi sans sélectionner la puce");
    if (bus.dead || ++bus.exchanges == bus.fail_at) return false;
    for (size_t i = 0; rx && i < n; i++) rx[i] = answer();
    return true;
}
static void h_output(oic_pin_t pin, bool level) {
    if (pin == OIC_PIN_CS) bus.cs = level;
    const uint8_t seen[2] = { (uint8_t)pin, level };
    if (!SELECTS(pin)) note(seen, sizeof seen);
    pins.level[pin] = level;
    bus.calls++;
}
static bool h_pwm(oic_pin_t pin, uint32_t hz, float duty) {
    used();
    CHECK(duty >= 0 && duty <= 1, "PWM à %g", (double)duty);
    const float seen[3] = { (float)pin, (float)hz, duty };
    note(seen, sizeof seen);
    pins.hz[pin] = hz;
    pins.duty[pin] = duty;
    return true;
}
static void h_input(oic_pin_t pin) { (void)pin; }
static bool h_read(oic_pin_t pin) { (void)pin; used(); return !bus.dead && (answer() & 1); }
static void h_delay(uint32_t us) { used(); bus.waited_us += us; }
static const oic_host_t HOST = { .abi = OIC_PLUGIN_ABI, .i2c = h_i2c, .spi_setup = h_spi_setup, .spi = h_spi, .pin_output = h_output,
                                 .pin_input = h_input, .pin_read = h_read, .delay_us = h_delay, .pwm = h_pwm };

static bool read_checked(const oic_plugin_t *d) {
    float v[ESSAY_COUNT + GUARD];
    for (int i = 0; i < ESSAY_COUNT + GUARD; i++) v[i] = SENTINEL;
    bus.calls = 0;
    bus.waited_us = 0;
    bool ok = d->read(v);
    CHECK(bus.waited_us < ESSAY_PERIOD_S * 1000000ull, "une lecture attend %u ms, plus que son rythme", (unsigned)(bus.waited_us / 1000));
    for (int i = ESSAY_COUNT; i < ESSAY_COUNT + GUARD; i++) CHECK(v[i] == SENTINEL, "écrit plus de %d mesure(s)", ESSAY_COUNT);
    for (int i = 0; ok && i < ESSAY_COUNT; i++) {
        if (ORDERS[i]) CHECK(v[i] == SENTINEL, "l'entité %d se commande, elle ne se lit pas", i + 1);
        else CHECK(__builtin_isfinite(v[i]) && v[i] != SENTINEL, "mesure %d pas rendue", i + 1);
    }
    return ok;
}

static bool same_pins(const pins_t *a) {
    for (int p = 0; p < OIC_PIN_COUNT; p++) {
        if (SELECTS(p)) continue;
        /* Un PWM à 0 et un PWM arrêté laissent tous deux la broche basse. */
        if (a->level[p] != pins.level[p] || a->duty[p] != pins.duty[p]) return false;
    }
    return true;
}
static uint64_t ordered(const oic_plugin_t *d, int i, float value) {
    trace = 14695981039346656037u;
    const uint64_t silence = trace;
    CHECK(d->write((uint32_t)i, value), "ordre %g de l'entité %d refusé", (double)value, i + 1);
    CHECK(trace != silence, "l'ordre %g de l'entité %d ne fait rien", (double)value, i + 1);
    return trace;
}
static bool ends_with(const uint8_t *tail, size_t n) { return said_len >= n && memcmp(said + said_len - n, tail, n) == 0; }
/* Une carte qui commande ne se dit prête que si TOUT son démarrage est passé. */
static void check_start_failures(const oic_plugin_t *d) {
    bus.exchanges = bus.fail_at = 0;
    CHECK(d->start(), "ne redémarre pas");
    const uint32_t needed = bus.exchanges;
    for (uint32_t k = 1; k <= needed && k <= 200; k++) {
        bus.exchanges = 0;
        bus.fail_at = k;
        CHECK(!d->start(), "démarre malgré l'échec de l'échange %u sur %u", (unsigned)k, (unsigned)needed);
    }
    bus.fail_at = 0;
    CHECK(d->start(), "ne redémarre pas après un échec");
}
/* La carte vient de démarrer. */
static int check_orders(const oic_plugin_t *d) {
    int given = 0;
    const pins_t started = pins;
    CHECK(!d->write(ESSAY_COUNT, 0), "ordre accepté pour une entité qui n'existe pas");
    for (int i = 0; i < ESSAY_COUNT; i++) {
        if (!ORDERS[i]) { CHECK(!d->write((uint32_t)i, 1), "ordre accepté pour une mesure"); continue; }
        const uint64_t off = ordered(d, i, 0);
        CHECK(same_pins(&started), "l'entité %d n'est pas éteinte au démarrage", i + 1);
        const uint64_t on = ordered(d, i, ORDERS[i]);
        CHECK(on != off, "l'entité %d : marche et arrêt font la même chose", i + 1);
        if (ORDERS[i] > 1) { const uint64_t half = ordered(d, i, ORDERS[i] / 2); CHECK(half != on && half != off, "l'entité %d : la moitié ne change rien", i + 1); ordered(d, i, ORDERS[i]); }
        given++;
        const uint32_t before = wired_calls;
        bus.dead = true;
        const bool lost = d->write((uint32_t)i, 0);
        CHECK(!lost || wired_calls == before, "l'ordre de l'entité %d passe pour exécuté, carte débranchée", i + 1);
        bus.dead = false;
        ordered(d, i, 0);   /* la suivante se vérifie seule */
    }
    if (bus.answer != NOISE) check_start_failures(d);
    for (int i = 0; i < ESSAY_COUNT; i++) if (ORDERS[i]) ordered(d, i, ORDERS[i]);
    /* L'arrêt et le démarrage doivent dire à la puce exactement ce que dit « tout éteindre ». */
    static uint8_t off[sizeof said];
    said_len = 0;
    for (int i = 0; i < ESSAY_COUNT; i++) if (ORDERS[i]) ordered(d, i, 0);
    const size_t off_len = said_len;
    memcpy(off, said, off_len);
    for (int i = 0; i < ESSAY_COUNT; i++) if (ORDERS[i]) ordered(d, i, ORDERS[i]);
    const bool steady = bus.answer != NOISE;   /* une puce qui répond n'importe quoi peut changer ce qu'on lui dit */
    said_len = 0;
    d->stop();
    CHECK(same_pins(&started) && (!steady || ends_with(off, off_len)), "l'arrêt n'éteint pas tout");
    said_len = 0;
    CHECK(d->start(), "ne redémarre pas après un arrêt");
    CHECK(same_pins(&started) && (!steady || ends_with(off, off_len)), "démarre allumée");
    return given;
}

int main(void) {
    int values = 0;
    uint32_t calls = 0;
    memset(&bus, 0, sizeof bus);
    const oic_plugin_t *d = oic_plugin_entry(&HOST);
    CHECK(d->kind == OIC_KIND_SENSOR && d->start && d->stop && (d->read || d->write), "ni mesure, ni ordre");

    bus.dead = true;
    CHECK(!d->start() || !d->read || !read_checked(d), "invente une mesure sans carte");

    for (int a = 0; a < ANSWERS; a++) {
        memset(&bus, 0, sizeof bus);
        memset(&pins, 0, sizeof pins);
        bus.answer = a;
        bool started = d->start();   /* refuser une réponse absurde est permis */
        calls += bus.calls;
        bool believed = false;
        uint32_t seed = 0;
        if (started && d->write) values += check_orders(d);
        for (int i = 0; started && d->read && i < 8; i++) {
            uint32_t before = bus.seed;
            if (read_checked(d)) { believed = true; seed = before; values++; }
            calls += bus.calls;
        }
        bus.dead = true;
        CHECK(!d->read || !read_checked(d), "invente une mesure quand on débranche la carte");
        bus.dead = false;
        bus.seed = seed;   /* la même réponse que lors d'une lecture réussie */
        CHECK(!believed || read_checked(d), "ne repart pas quand la carte revient");
        d->stop();
    }
    CHECK(calls, "ne parle jamais à la puce");
    CHECK(values || !d->write || ESSAY_ADDRESS >= 0 || ESSAY_SPI, "ne démarre jamais, alors qu'aucune puce ne peut le refuser");
    if (!s_fail) printf("%s : OK%s\n", ESSAY_ID, values ? "" : " (la puce simulée n'a jamais été crue : rien n'a été lu ni commandé)");
    return s_fail;
}

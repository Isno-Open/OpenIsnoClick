/* L'OLED C (colle et pilote officiel de MikroE) face à un SSD1351 simulé, qui garde ce que la dalle montrerait. */
#include <stdio.h>
#include <string.h>

#include "oic_plugin.h"

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host);
static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

#define COL_OFF 16
static struct {
    uint8_t ram[96][128][2], reg[256][3], cmd; int argc;
    int col, row, half; bool on; bool pin[OIC_PIN_COUNT]; unsigned resets; uint32_t hz; bool broken; unsigned calls;
} p;

static void command(uint8_t c) {
    p.cmd = c; p.argc = 0;
    if (c == 0xAE) p.on = false;
    if (c == 0xAF) p.on = true;
    if (c == 0x5C) { p.col = p.reg[0x15][0]; p.row = p.reg[0x75][0]; p.half = 0; }
}
static void data(uint8_t d) {
    if (p.cmd != 0x5C) { if (p.argc < 3) p.reg[p.cmd][p.argc] = d; p.argc++; return; }
    CHECK(p.row < 96 && p.col < 128, "point hors de la mémoire : %d, %d", p.col, p.row);
    if (p.row < 96 && p.col < 128) p.ram[p.row][p.col][p.half] = d;
    if (++p.half < 2) return;
    p.half = 0;
    if (++p.col > p.reg[0x15][1]) { p.col = p.reg[0x15][0]; if (++p.row > p.reg[0x75][1]) p.row = p.reg[0x75][0]; }
}
static bool h_spi(const uint8_t *tx, uint8_t *rx, size_t n) {
    p.calls++;
    if (p.broken) return false;
    CHECK(!p.pin[OIC_PIN_CS], "envoi sans sélectionner la dalle");
    CHECK(p.pin[OIC_PIN_RST] && p.pin[OIC_PIN_INT], "envoi à une dalle éteinte ou en remise à zéro");
    CHECK(!p.pin[OIC_PIN_AN], "R/W doit rester bas");
    CHECK(rx == NULL, "la dalle ne se lit pas");
    for (size_t i = 0; i < n; i++) { if (p.pin[OIC_PIN_PWM]) data(tx[i]); else command(tx[i]); }
    return true;
}
static bool h_setup(uint32_t hz, uint8_t mode) { p.hz = hz; CHECK(mode == 0, "mode SPI %u", mode); return true; }
static void h_out(oic_pin_t pin, bool level) { if (pin == OIC_PIN_RST && p.pin[pin] && !level) p.resets++; p.pin[pin] = level; }
static void h_delay(uint32_t us) { (void)us; }
static const oic_host_t HOST = { .abi = OIC_PLUGIN_ABI, .spi_setup = h_setup, .spi = h_spi, .pin_output = h_out, .delay_us = h_delay };

static void expect(uint8_t reg, int n, uint8_t a, uint8_t b, uint8_t c) {
    const uint8_t v[3] = { a, b, c };
    CHECK(memcmp(p.reg[reg], v, (size_t)n) == 0, "registre %02X : %02X %02X %02X", reg, p.reg[reg][0], p.reg[reg][1], p.reg[reg][2]);
}

int main(void) {
    memset(&p, 0, sizeof p);   /* l'émulateur lance cet essai deux fois */
    memset(p.ram, 0xEE, sizeof p.ram);
    const oic_plugin_t *d = oic_plugin_entry(&HOST);
    CHECK(d->kind == OIC_KIND_DISPLAY && !d->read, "pas un écran");
    CHECK(d->start(), "démarrage raté");
    CHECK(p.on && p.resets == 1 && p.hz == 6000000, "allumée %d, %u remise(s) à zéro, %u Hz", p.on, p.resets, (unsigned)p.hz);
    /* Les réglages qu'OpenProfalux emploie depuis la 0.2.23 sur une vraie dalle (boards/mikrobus/oled-c.json). */
    expect(0xA0, 1, 50, 0, 0); expect(0xA1, 1, 128, 0, 0); expect(0xA2, 1, 32, 0, 0); expect(0xBE, 1, 5, 0, 0);
    expect(0xB3, 1, 241, 0, 0); expect(0xB1, 1, 50, 0, 0); expect(0xB6, 1, 1, 0, 0); expect(0xC7, 1, 207, 0, 0);
    expect(0xCA, 1, 95, 0, 0); expect(0xC1, 3, 138, 81, 138); expect(0xB4, 3, 160, 181, 85);
    for (int y = 0; y < 96; y++) for (int x = 0; x < 96; x++) CHECK(!p.ram[y][COL_OFF + x][0] && !p.ram[y][COL_OFF + x][1], "%d,%d pas effacé", x, y);

    /* Une zone au milieu, en deux envois : elle seule change, à sa place, dans l'ordre. */
    uint8_t px[5 * 4 * 2];
    for (size_t i = 0; i < sizeof px; i++) px[i] = (uint8_t)(i + 1);
    CHECK(d->window(10, 20, 5, 4), "zone refusée");
    p.calls = 0;
    CHECK(d->pixels(px, 7) && d->pixels(px + 7, sizeof px - 7), "points refusés");
    CHECK(p.calls == 2, "%u envois pour deux morceaux", p.calls);
    for (int y = 0; y < 96; y++) for (int x = 0; x < 96; x++) {
        bool in = x >= 10 && x < 15 && y >= 20 && y < 24;
        int i = ((y - 20) * 5 + x - 10) * 2;
        CHECK(p.ram[y][COL_OFF + x][0] == (in ? px[i] : 0) && p.ram[y][COL_OFF + x][1] == (in ? px[i + 1] : 0), "point %d,%d", x, y);
    }
    CHECK(d->window(0, 0, 96, 96) && d->window(95, 95, 1, 1), "zone permise refusée");
    CHECK(!d->window(90, 0, 7, 1) && !d->window(0, 96, 1, 1) && !d->window(0, 0, 0, 1), "zone hors de l'écran acceptée");

    CHECK(d->brightness(0) && !p.on, "0 n'éteint pas");
    CHECK(d->brightness(20) && p.on && p.reg[0xC7][0] == 0xC3, "20 %% : %02X", p.reg[0xC7][0]);
    CHECK(d->brightness(100) && p.reg[0xC7][0] == 0xCF, "100 %% : %02X", p.reg[0xC7][0]);
    p.broken = true;
    CHECK(!d->window(0, 0, 1, 1) && !d->pixels(px, 2) && !d->brightness(50) && !d->start(), "bus en panne non signalé");
    p.broken = false;
    CHECK(d->start(), "ne repart pas après une panne");
    d->stop();
    CHECK(!p.on && !p.pin[OIC_PIN_INT], "arrêt : la dalle reste alimentée");
    if (!s_fail) puts("OLED C : OK");
    return s_fail;
}

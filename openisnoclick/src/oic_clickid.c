/* Voir oic_clickid.h. */
#include "oic_clickid.h"

#include <string.h>

#define ROM_READ     0x33
#define ROM_SKIP     0xCC
#define ROM_SIZE     8
#define FAMILY       0xCC   /* celle que MikroE a fait graver */
#define MEMORY_READ  0x69
#define RELEASE      0xAA
#define DONE         0xAA
#define DONE_MS      15     /* le pilote officiel attend 10 ms, celui de Linux 10 à 15 */
#define FACTORY_PAGE 0

static uint8_t crc8(const uint8_t *data, size_t len) {   /* Dallas : x^8 + x^5 + x^4 + 1 */
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = crc & 1 ? crc >> 1 ^ 0x8C : crc >> 1;
    }
    return crc;
}
static uint16_t crc16(const uint8_t *data, size_t len) {   /* x^16 + x^15 + x^2 + 1, envoyée complémentée */
    uint16_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = crc & 1 ? crc >> 1 ^ 0xA001 : crc >> 1;
    }
    return (uint16_t)~crc;
}
static void take(const oic_wire_t *w, uint8_t *out, size_t len) { while (len--) *out++ = w->read(); }
static bool sealed(const oic_wire_t *w, const uint8_t *data, size_t len) {
    uint8_t sum[2];
    take(w, sum, sizeof sum);
    return (sum[0] | sum[1] << 8) == crc16(data, len);
}

static bool page(const oic_wire_t *w, uint8_t number, uint8_t out[OIC_CLICKID_PAGE]) {
    const uint8_t command[] = { MEMORY_READ, number };
    uint8_t answer[1 + OIC_CLICKID_PAGE];
    if (!w->reset()) return false;
    w->write(ROM_SKIP);
    for (size_t i = 0; i < sizeof command; i++) w->write(command[i]);
    if (!sealed(w, command, sizeof command)) return false;
    w->write(RELEASE);
    w->wait_ms(DONE_MS);
    take(w, answer, sizeof answer);
    if (!sealed(w, answer, sizeof answer) || answer[0] != DONE) return false;
    memcpy(out, answer + 1, OIC_CLICKID_PAGE);
    return true;
}

bool oic_clickid_read(const oic_wire_t *w, oic_clickid_t *out) {
    uint8_t rom[ROM_SIZE], p[OIC_CLICKID_PAGE];
    oic_clickid_t id = { 0 };
    if (!w->reset()) return false;
    w->write(ROM_READ);
    take(w, rom, sizeof rom);
    if (rom[0] != FAMILY || crc8(rom, sizeof rom) != 0) return false;   /* la somme de tout, la sienne comprise, est nulle */
    if (!page(w, FACTORY_PAGE, p)) return false;
    id.rev_major = p[0];
    id.rev_minor = p[1];
    id.mpn = (uint16_t)(p[4] << 8 | p[5]);
    /* Une mémoire vierge ou effacée ne nomme aucune carte. */
    if (id.mpn == 0 || id.mpn == UINT16_MAX) return false;
    for (size_t i = 0; i < OIC_CLICKID_NAME - 1; i++) {
        const char c = (char)p[6 + i];
        if (c < ' ' || c > '~') break;
        id.name[i] = c;
    }
    for (size_t n = strlen(id.name); n && id.name[n - 1] == ' '; n--) id.name[n - 1] = 0;
    *out = id;
    return true;
}

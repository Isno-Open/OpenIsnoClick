/* Lit un index sur l'entrée, par morceaux de toutes tailles, et redit ce que la carte y comprend. */
#include <stdio.h>
#include <string.h>

#include "oic_index.h"

/* La carte des essais (test/fixtures/board.json). */
#define PINS 0xCFF
#define MA_3V3 200
#define MA_5V 0

static void say(const oic_offer_t *o, void *ctx) {
    ++*(int *)ctx;
    printf("%s %s %u %u %d %u %u %u %u [%s] %d\n", o->id, o->version, (unsigned)o->abi, (unsigned)o->size, o->display, o->i2c_address,
           o->id_register, o->id_mask, o->id_value, o->name, oic_offer_fits(o, PINS, MA_3V3, MA_5V));
}
static void count(const oic_offer_t *o, void *ctx) { (void)o; ++*(int *)ctx; }

int main(void) {
    static char text[65536];
    const size_t len = fread(text, 1, sizeof text, stdin);
    oic_index_t ix;
    int said = 0;
    oic_index_begin(&ix, say, &said);
    oic_index_feed(&ix, text, len);
    const bool ok = oic_index_end(&ix);
    for (size_t step = 1; step < 40; step++) {   /* le découpage ne change rien */
        int seen = 0;
        oic_index_begin(&ix, count, &seen);
        for (size_t at = 0; at < len; at += step) oic_index_feed(&ix, text + at, len - at < step ? len - at : step);
        if (oic_index_end(&ix) != ok || seen != said) { fprintf(stderr, "morceaux de %zu : %d Click au lieu de %d\n", step, seen, said); return 2; }
    }
    return ok ? 0 : 1;
}

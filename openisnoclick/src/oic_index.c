/* Voir oic_index.h. */
#include "oic_index.h"

#include <stdlib.h>
#include <string.h>

#define HEAD "OIC-INDEX 2"
#define SEPARATOR '|'

void oic_index_begin(oic_index_t *ix, oic_on_offer_t on_offer, void *ctx) {
    memset(ix, 0, sizeof *ix);
    ix->on_offer = on_offer;
    ix->ctx = ctx;
}

/* Le champ suivant, terminé par un zéro. NULL : la ligne est finie. */
static char *field(char **at) {
    char *start = *at;
    if (!start) return NULL;
    char *end = strchr(start, SEPARATOR);
    if (end) *end++ = 0;
    *at = end;
    return start;
}
static bool text(char **at, char *out, size_t cap) {
    const char *f = field(at);
    if (!f || !*f || strlen(f) >= cap) return false;
    strcpy(out, f);
    return true;
}
static bool number(char **at, uint32_t max, uint32_t *out) {
    const char *f = field(at);
    char *end;
    if (!f || *f < '0' || *f > '9') return false;
    unsigned long v = strtoul(f, &end, 10);
    if (*end || v > max) return false;
    *out = (uint32_t)v;
    return true;
}
/* Un mot parmi deux : vrai dans *second si c'est le deuxième. */
static bool either(char **at, const char *a, const char *b, bool *second) {
    const char *f = field(at);
    if (!f) return false;
    *second = strcmp(f, b) == 0;
    return *second || strcmp(f, a) == 0;
}

static bool parse(char *line, oic_offer_t *o) {
    uint32_t address, reg, mask, value, ma;
    memset(o, 0, sizeof *o);
    if (!text(&line, o->id, sizeof o->id) || !text(&line, o->version, sizeof o->version) || !number(&line, UINT32_MAX, &o->abi)
        || !number(&line, UINT32_MAX, &o->size) || !either(&line, "entities", "display", &o->display) || !number(&line, 0x7F, &address)
        || !number(&line, UINT8_MAX, &reg) || !number(&line, UINT16_MAX, &mask) || !number(&line, UINT16_MAX, &value)
        || !either(&line, "3v3", "5v", &o->rail_5v) || !number(&line, UINT16_MAX, &ma) || !number(&line, UINT32_MAX, &o->pins)
        || !text(&line, o->name, sizeof o->name)) return false;
    o->i2c_address = (uint8_t)address; o->id_register = (uint8_t)reg;
    o->id_mask = (uint16_t)mask; o->id_value = (uint16_t)value; o->max_ma = (uint16_t)ma;
    /* L'id devient une adresse web : rien d'autre que ce que le schéma permet. */
    return strspn(o->id, "abcdefghijklmnopqrstuvwxyz0123456789-") == strlen(o->id);
}

static void end_of_line(oic_index_t *ix) {
    const bool whole = ix->used < sizeof ix->line;
    oic_offer_t offer;
    if (whole) ix->line[ix->used] = 0;
    ix->used = 0;
    if (!ix->headed) {
        ix->headed = whole && strcmp(ix->line, HEAD) == 0;
        ix->bad = !ix->headed;
    } else if (whole && parse(ix->line, &offer)) {
        ix->on_offer(&offer, ix->ctx);
    }
}

bool oic_index_feed(oic_index_t *ix, const char *data, size_t len) {
    for (size_t i = 0; i < len && !ix->bad; i++) {
        if (data[i] == '\n') end_of_line(ix);
        else if (ix->used < sizeof ix->line) ix->line[ix->used++] = data[i];   /* plein : la ligne sera sautée */
    }
    return !ix->bad;
}

bool oic_index_end(const oic_index_t *ix) { return ix->headed && !ix->bad && ix->used == 0; }

bool oic_offer_fits(const oic_offer_t *o, uint32_t board_pins, uint32_t max_ma_3v3, uint32_t max_ma_5v) {
    return (o->pins & ~board_pins) == 0 && o->max_ma <= (o->rail_5v ? max_ma_5v : max_ma_3v3);
}

/* Voir oic_send.h. */
#include "oic_send.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Une lecture n'arrive jamais à la milliseconde près : sans cette marge, un envoi sur deux sauterait. */
#define SLACK_MS 1000
/* « 20,1 - 20,0 » fait un peu moins de 0,1 en virgule flottante : un écart égal au seuil doit partir. */
#define NEARLY   0.995f

/* Un nombre positif, rien d'autre : ni « nan », ni « 0x10 », ni « 5 min ». */
static bool number(const char *text, double max, float *out) {
    const size_t n = strlen(text);
    if (!n || n > 12 || strspn(text, "0123456789.") != n) return false;
    char *end;
    const double v = strtod(text, &end);
    if (*end || v > max) return false;
    *out = (float)v;
    return true;
}
void oic_send_default(oic_send_t *s, const char *id, uint32_t period_s) {
    memset(s, 0, sizeof *s);
    snprintf(s->id, sizeof s->id, "%s", id);
    s->every_s = period_s < OIC_SEND_EVERY_MIN ? OIC_SEND_EVERY_MIN : period_s;
}
static int find(const oic_send_t *s, const char *slug) {
    int i = 0;
    while (i < s->count && strcmp(s->by[i].slug, slug) != 0) i++;
    return i;
}
float oic_send_change(const oic_send_t *s, const char *slug) {
    const int i = find(s, slug);
    return i < s->count ? s->by[i].change : 0;
}
bool oic_send_set_every(oic_send_t *s, const char *text) {
    float v;
    if (!number(text, OIC_SEND_EVERY_MAX, &v) || v < OIC_SEND_EVERY_MIN || v != floorf(v)) return false;
    s->every_s = (uint32_t)v;
    return true;
}
bool oic_send_set_change(oic_send_t *s, const char *slug, const char *text) {
    float v;
    const int i = find(s, slug);
    if (!number(text, OIC_SEND_CHANGE_MAX, &v) || (v > 0 && v < OIC_SEND_CHANGE_MIN) || !*slug || strlen(slug) >= sizeof s->by[0].slug || i >= OIC_SEND_MAX) return false;
    if (i == s->count) { strcpy(s->by[i].slug, slug); s->count++; }
    s->by[i].change = v;
    return true;
}
bool oic_send_due(const oic_send_t *s, const char *slug, uint32_t kind, const oic_sent_t *last, float value, int64_t now_ms) {
    if (!last->ever || now_ms - last->at_ms + SLACK_MS >= (int64_t)s->every_s * 1000) return true;
    if (kind != OIC_KIND_NUMBER) return value != last->value;
    const float change = oic_send_change(s, slug);
    return change > 0 && fabsf(value - last->value) >= change * NEARLY;
}
uint32_t oic_send_pace_ms(const oic_send_t *s, uint32_t period_s) {
    for (int i = 0; i < s->count; i++) if (s->by[i].change > 0) return OIC_SEND_WATCH_MS;
    return s->every_s != period_s ? OIC_SEND_WATCH_MS : 0;
}
bool oic_send_print(const oic_send_t *s, char *out, size_t cap) {
    int n = snprintf(out, cap, "%s;%u;", s->id, (unsigned)s->every_s);
    for (int i = 0, first = 1; n > 0 && (size_t)n < cap && i < s->count; i++) {
        if (s->by[i].change <= 0) continue;
        n += snprintf(out + n, cap - (size_t)n, "%s%s=%.3f", first ? "" : ",", s->by[i].slug, (double)s->by[i].change);
        first = 0;
    }
    return n > 0 && (size_t)n < cap;
}
bool oic_send_parse(oic_send_t *s, const char *text) {
    char copy[OIC_SEND_TEXT_MAX];
    oic_send_t read;
    if (strlen(text) >= sizeof copy) return false;
    strcpy(copy, text);
    char *every = strchr(copy, ';'), *list = every ? strchr(every + 1, ';') : NULL;
    if (!list) return false;
    *every++ = 0;
    *list++ = 0;
    if (!*copy || strlen(copy) >= sizeof read.id) return false;
    oic_send_default(&read, copy, 0);
    if (!oic_send_set_every(&read, every)) return false;
    while (*list) {
        char *next = strchr(list, ','), *value = strchr(list, '=');
        if (next) *next = 0;
        if (!value || (next && value > next)) return false;
        *value++ = 0;
        if (!oic_send_set_change(&read, list, value)) return false;
        if (!next) break;
        list = next + 1;
    }
    *s = read;
    return true;
}

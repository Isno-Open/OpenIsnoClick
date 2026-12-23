/* Une vue construite à la volée par la page (le concepteur), et dessinée par le même moteur. */
#include <string.h>

#include "oic_view.h"

#define EXPORT(name) __attribute__((export_name(#name)))
#define ITEMS 64
#define PARTS 6
#define WORDS 12
#define RULES 3
#define VALUES 10
#define SIDE 96
__attribute__((import_module("env"), import_name("value"))) extern int js_value(const char *entity, float *number, char *text);

static struct { oic_part_t parts[PARTS]; oic_word_t words[WORDS]; oic_rule_t when[RULES]; const char *values[RULES][VALUES]; oic_range_t ranges[RULES][VALUES]; oic_tint_t tint[RULES]; uint8_t icon[OIC_ICON_SIDE]; } s_more[ITEMS];
static oic_widget_t s_items[ITEMS];
static oic_screen_t s_screen = { "draft", SIDE, SIDE, s_items, 0 };
static oic_view_t *s_view;
static char s_text[24000];
static size_t s_used;
static uint8_t s_image[SIDE * SIDE * 2];
static bool value(const char *entity, oic_value_t *out) { memset(out, 0, sizeof *out); return js_value(entity, &out->number, out->text); }

/* Une place pour un texte de n octets, zéro compris ; NULL : plus de place. */
EXPORT(d_text) char *d_text(uint32_t n) { char *at = s_used + n <= sizeof s_text ? s_text + s_used : NULL; if (at) s_used += n; return at; }
EXPORT(d_reset) void d_reset(void) { oic_release(s_view); s_view = NULL; s_screen.count = 0; s_used = 0; memset(s_items, 0, sizeof s_items); memset(s_more, 0, sizeof s_more); }
EXPORT(d_item) int d_item(int type, int align, int x, int y, int w, int h, int scale, int color, float low, float high, int column_ms, const char *entity, const char *empty) {
    if (s_screen.count >= ITEMS) return -1;
    const int n = (int)s_screen.count++;
    s_items[n] = (oic_widget_t){ .type = type, .align = align, .x = x, .y = y, .w = w, .h = h, .scale = scale, .color = color, .low = low, .high = high, .column_ms = column_ms, .entity = entity, .empty = empty,
                                 .parts = s_more[n].parts, .when = s_more[n].when, .color_if = s_more[n].tint, .icon = s_more[n].icon };
    return n;
}
EXPORT(d_icon) void d_icon(int n, int row, int bits) { s_more[n].icon[row] = bits; }
EXPORT(d_part) void d_part(int n, const char *text, const char *entity, int kind, int precision) {
    if (s_items[n].parts_count < PARTS) s_more[n].parts[s_items[n].parts_count++] = (oic_part_t){ .text = text, .entity = entity, .kind = kind, .precision = precision, .words = s_more[n].words };
}
EXPORT(d_word) void d_word(int n, const char *word, const char *shown) {   /* les mêmes mots pour tous les morceaux, comme gen_screen.py */
    for (int i = 0; i < s_items[n].parts_count; i++) if (s_more[n].parts[i].words_count < WORDS) { s_more[n].words[s_more[n].parts[i].words_count] = (oic_word_t){ word, shown }; s_more[n].parts[i].words_count++; }
}
EXPORT(d_when) void d_when(int n, const char *entity) { if (s_items[n].when_count < RULES) { const int r = s_items[n].when_count++; s_more[n].when[r] = (oic_rule_t){ entity, s_more[n].values[r], 0, s_more[n].ranges[r], 0 }; } }
EXPORT(d_is) void d_is(int n, const char *word) { oic_rule_t *r = &s_more[n].when[s_items[n].when_count - 1]; if (r->values_count < VALUES) s_more[n].values[s_items[n].when_count - 1][r->values_count++] = word; }
EXPORT(d_range) void d_range(int n, float low, float high) { oic_rule_t *r = &s_more[n].when[s_items[n].when_count - 1]; if (r->ranges_count < VALUES) s_more[n].ranges[s_items[n].when_count - 1][r->ranges_count++] = (oic_range_t){ low, high }; }
EXPORT(d_tint) void d_tint(int n, const char *entity, int color) { if (s_items[n].color_if_count < RULES) s_more[n].tint[s_items[n].color_if_count++] = (oic_tint_t){ entity, color }; }
EXPORT(d_draw) uint8_t *d_draw(uint32_t now_ms) {
    if (!s_view && !(s_view = oic_view_new(&s_screen))) return NULL;
    oic_view_update(s_view, value, now_ms);
    oic_view_render(s_view, 0, SIDE, s_image);
    return s_image;
}

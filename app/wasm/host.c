/* Le pilote complet d'un écran (plugin/display), dans une page : la dalle est un tampon, le firmware est du JavaScript. */
#include <stdlib.h>
#include <string.h>

#include "oic_plugin.h"

#define SIDE 96
#define EXPORT(name) __attribute__((export_name(#name)))
__attribute__((import_module("env"), import_name("value"))) extern int js_value(const char *entity, float *number, char *text);

static uint8_t s_ram[SIDE * SIDE * 2];
static struct { unsigned x, y, w, h, at; int light; } d;
static bool on(void) { return true; }
static void off(void) { d.light = 0; }
static bool window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) { d.x = x; d.y = y; d.w = w; d.h = h; d.at = 0; return true; }
static bool pixels(const uint8_t *px, size_t len) {
    for (size_t i = 0; i < len; i++, d.at++) s_ram[2 * ((d.y + d.at / 2 / d.w) * SIDE + d.x + d.at / 2 % d.w) + d.at % 2] = px[i];
    return true;
}
static bool light(uint8_t percent) { d.light = percent; return true; }
const oic_click_t OIC_CLICK = { .id = "page", .width = SIDE, .height = SIDE };
const oic_plugin_t *oic_plugin_entry(const oic_host_t *host) {
    static const oic_plugin_t GLUE = { .kind = OIC_KIND_DISPLAY, .start = on, .stop = off, .window = window, .pixels = pixels, .brightness = light };
    (void)host;
    return &GLUE;
}
static bool value(const char *entity, oic_value_t *out) { memset(out, 0, sizeof *out); return js_value(entity, &out->number, out->text); }
static void *take(size_t n) { return calloc(1, n); }

const oic_plugin_t *oic_display_entry(const oic_host_t *host);
static oic_host_t s_host = { .abi = OIC_PLUGIN_ABI, .value = value, .alloc = take, .release = free };
static const oic_plugin_t *s_plugin;
static char s_firmware[32];
EXPORT(name) char *name(void) { return s_firmware; }
EXPORT(start) void start(void) {
    if (s_plugin) s_plugin->stop();
    memset(s_ram, 0, sizeof s_ram);
    s_host.firmware = s_firmware;
    s_plugin = oic_display_entry(&s_host);
    s_plugin->start();
}
EXPORT(show) int show(uint32_t now_ms) { return s_plugin->show(now_ms); }
EXPORT(set) int set(uint32_t which, float v) { return s_plugin->write(which, v); }
EXPORT(ram) uint8_t *ram(void) { return s_ram; }
EXPORT(brightness) int brightness(void) { return d.light; }

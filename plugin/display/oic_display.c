/* Un écran complet dans son pilote : la colle de la Click (oic_plugin_entry) ne sait que remplir une zone ; ici s'y
 * ajoutent le dessin et les vues. Le firmware appelle `show`, et répond quand on lui demande une valeur. */
#include <string.h>

#include "oic_panel.h"
#include "oic_show.h"

const oic_plugin_t *oic_plugin_entry(const oic_host_t *host);
extern const oic_click_t OIC_CLICK;

static const oic_host_t *s_host;
static const oic_plugin_t *s_glue;
static oic_plugin_t s_plugin;
static oic_panel_t *s_panel;
static oic_choice_t *s_choice;
static float s_settings[OIC_SETTING_COUNT];

void *oic_alloc(size_t size) { return s_host->alloc(size); }
void oic_release(void *memory) { if (memory) s_host->release(memory); }

static void forget(void) {
    oic_panel_free(s_panel);
    oic_release(s_choice);
    s_panel = NULL;
    s_choice = NULL;
}
/* Ce qu'on montre de ce firmware ; NULL : personne n'a encore décrit ses vues. */
static const oic_show_t *known(void) {
    for (size_t i = 0; s_host->firmware && i < OIC_SHOW_COUNT; i++) if (strcmp(OIC_SHOWS[i].firmware, s_host->firmware) == 0) return &OIC_SHOWS[i];
    return NULL;
}
/* À la première image : tant que rien n'est demandé, rien n'est pris. */
static bool prepare(void) {
    const oic_show_t *show = known();
    if (s_panel || !show) return s_panel != NULL;
    s_choice = oic_choice_new(show);
    s_panel = s_choice ? oic_panel_new(s_glue, OIC_CLICK.width, OIC_CLICK.height, show->screens, show->count) : NULL;
    if (!s_panel) forget();
    return s_panel != NULL;
}
/* Les réglages, comme les ordres d'un relais : le firmware les annonce, les retient, et les redonne au démarrage. */
static bool start(void) {
    const oic_show_t *show = known();
    if (show) memcpy(s_settings, show->defaults, sizeof s_settings);
    return s_glue->start();
}
static bool settings(float *values) { memcpy(values, s_settings, sizeof s_settings); return true; }
static bool set(uint32_t which, float value) {
    if (which >= OIC_SETTING_COUNT || !(value >= 0 && value <= 100)) return false;
    s_settings[which] = value;
    if (s_choice) oic_wake(s_choice);
    return true;
}
static bool show(uint32_t now_ms) {
    uint8_t brightness = 0;
    if (!prepare()) return false;
    const char *screen = oic_choose(s_choice, s_host->value, s_settings, now_ms, &brightness);
    return oic_panel_tick(s_panel, s_host->value, screen, brightness, now_ms);
}
static bool copy(uint8_t *rgb565_be) {
    if (!s_panel) return false;
    oic_panel_copy(s_panel, rgb565_be);
    return true;
}
static void stop(void) {
    s_glue->stop();
    forget();
}

const oic_plugin_t *oic_display_entry(const oic_host_t *host) {
    s_host = host;
    s_glue = oic_plugin_entry(host);
    s_plugin = *s_glue;
    s_plugin.start = start;
    s_plugin.stop = stop;
    s_plugin.read = settings;
    s_plugin.write = set;
    s_plugin.show = show;
    s_plugin.copy = copy;
    return &s_plugin;
}

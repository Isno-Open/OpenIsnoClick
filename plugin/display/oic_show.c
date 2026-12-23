/* Voir oic_show.h. */
#include "oic_show.h"

#include <string.h>

#define MINUTE_MS 60000.0f

typedef struct { uint32_t since_ms; bool on; } moment_t;   /* la dernière fois que c'était vrai ; on : au moins une */
struct oic_choice {
    const oic_show_t *show;
    moment_t awake;
    bool dimmed;
    moment_t *turns;
    uint32_t seen[];   /* l'empreinte de chaque entité suivie : `wake`, puis `changed` de chaque tour */
};

oic_choice_t *oic_choice_new(const oic_show_t *show) {
    size_t watched = show->wake_count;
    for (int i = 0; i < show->turns_count; i++) watched += show->turns[i].changed_count;
    const size_t fixed = sizeof(oic_choice_t) + watched * sizeof(uint32_t);
    oic_choice_t *c = oic_alloc(fixed + show->turns_count * sizeof(moment_t));
    if (!c) return NULL;
    c->show = show;
    c->turns = (moment_t *)((uint8_t *)c + fixed);
    return c;
}

/* 0 : pas de valeur. */
static uint32_t print_of(const oic_value_t *v) {
    uint32_t bits, h = 2166136261u;
    memcpy(&bits, &v->number, sizeof bits);
    h = (h ^ bits) * 16777619u;
    /* Une date se redit autrement avec le temps (« il y a 3 min ») : son instant seul compte. */
    for (const char *t = v->number != 0 ? "" : v->text; *t; t++) h = (h ^ (uint8_t)*t) * 16777619u;
    return h | 1;
}
/* Une de ces entités a-t-elle changé ? Toutes sont relues : aucun changement n'est vu deux fois. */
static bool changed(const char *const *names, uint8_t count, uint32_t *seen, oic_source_t source) {
    bool any = false;
    for (int i = 0; i < count; i++) {
        oic_value_t v;
        const uint32_t now = oic_read(source, names[i], &v) ? print_of(&v) : 0;
        any |= now != seen[i];
        seen[i] = now;
    }
    return any;
}
/* Vrai à présent, ou depuis moins de ms (juste aussi quand l'horloge fait le tour). */
static bool within(moment_t *m, bool now_true, uint32_t now, uint32_t ms) {
    if (now_true) *m = (moment_t){ now, true };
    else if (m->on && now - m->since_ms >= ms) m->on = false;
    return m->on;
}

void oic_wake(oic_choice_t *c) { c->awake = (moment_t){ 0, false }; }   /* comme au départ */
static bool before(uint32_t ms, float minutes) { return (float)ms < minutes * MINUTE_MS; }

const char *oic_choose(oic_choice_t *c, oic_source_t source, const float settings[OIC_SETTING_COUNT], uint32_t now, uint8_t *brightness) {
    const oic_show_t *s = c->show;
    uint32_t *seen = c->seen;
    const char *screen = NULL;
    const bool woken = changed(s->wake, s->wake_count, seen, source);
    seen += s->wake_count;
    for (int i = 0; i < s->turns_count; i++) {
        const oic_turn_t *t = &s->turns[i];
        const bool moved = changed(t->changed, t->changed_count, seen, source);
        seen += t->changed_count;
        const bool always = !t->when_count && !t->changed_count;
        const bool due = within(&c->turns[i], always || moved || (t->when_count && oic_rules_hold(t->when, t->when_count, source)), now, t->for_ms);
        if (due && !screen) screen = t->screen;
    }
    const bool started = !c->awake.on && !c->awake.since_ms;
    if (woken || started) { c->awake = (moment_t){ now ? now : 1, true }; c->dimmed = false; }
    const uint32_t still = now - c->awake.since_ms;
    const float full = settings[OIC_SETTING_LIGHT], dim = settings[OIC_SETTING_DIM] < full ? settings[OIC_SETTING_DIM] : full;
    if (settings[OIC_SETTING_OFF_AFTER] > 0 && !before(still, settings[OIC_SETTING_OFF_AFTER])) c->awake.on = false;   /* le reste, même quand l'horloge a fait le tour */
    /* Atténuée une fois, elle le reste jusqu'au prochain changement, pour la même raison. */
    if (!c->awake.on || (settings[OIC_SETTING_DIM_AFTER] > 0 && !before(still, settings[OIC_SETTING_DIM_AFTER]))) c->dimmed = true;
    float light = !c->dimmed ? full : c->awake.on || (s->lit_count && oic_rules_hold(s->lit, s->lit_count, source)) ? dim : 0;
    if (s->bright_count && oic_rules_hold(s->bright, s->bright_count, source)) light = full;
    *brightness = (uint8_t)(light + 0.5f);
    return screen;
}

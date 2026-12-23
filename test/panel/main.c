/* Un écran entier, comme dans son pilote (oic_display.c) : une dalle qui retient ce qu'on lui envoie, et un firmware qui
 * répond aux entités. Les vues sont celles de test/fixtures/display/demo, passées par le vrai générateur. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oic_plugin.h"

#define W 24
#define H 20   /* pas un multiple d'une bande : la dernière est plus courte */
#define SECOND 1000u
#define MINUTE (60 * SECOND)
static int s_fail;
#define CHECK(c, what) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : %s\n", __LINE__, what); } } while (0)

/* --- La dalle, et sa colle ------------------------------------------------------------------------------------ */
static struct { uint8_t ram[H * W * 2]; unsigned x, y, w, h, at, sends, starts, stops; int light, lights; bool broken, dark_when_sent; } d;
static bool start(void) { d.starts++; return true; }
static void stop(void) { d.stops++; }
static bool window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    if (d.broken) return false;
    CHECK(x + w <= W && y + h <= H, "zone hors de la dalle");
    d.x = x; d.y = y; d.w = w; d.h = h; d.at = 0;
    return true;
}
static bool pixels(const uint8_t *px, size_t len) {
    if (d.broken) return false;
    CHECK(d.at + len == 2u * d.w * d.h, "la zone n'est pas remplie juste");
    for (size_t i = 0; i < len; i++, d.at++) d.ram[2 * ((d.y + d.at / 2 / d.w) * W + d.x + d.at / 2 % d.w) + d.at % 2] = px[i];
    d.sends++;
    if (d.light <= 0) d.dark_when_sent = true;
    return true;
}
static bool brightness(uint8_t percent) { if (d.broken) return false; d.light = percent; d.lights++; return true; }
const oic_plugin_t *oic_plugin_entry(const oic_host_t *host) {
    static const oic_plugin_t GLUE = { .kind = OIC_KIND_DISPLAY, .start = start, .stop = stop, .window = window, .pixels = pixels, .brightness = brightness };
    (void)host;
    return &GLUE;
}
const oic_click_t OIC_CLICK = { .id = "demo", .width = W, .height = H };

/* --- Le firmware ------------------------------------------------------------------------------------------------ */
static struct { const char *alarm, *state, *seen; float level, seen_at; } f = { OIC_OFF, "idle", NULL, 50, 0 };
static bool word(const char *w, oic_value_t *out) { if (w) strcpy(out->text, w); return w != NULL; }
static bool value(const char *entity, oic_value_t *out) {
    if (strcmp(entity, "room.alarm") == 0) return word(f.alarm, out);
    if (strcmp(entity, "room.state") == 0) return word(f.state, out);
    if (strcmp(entity, "room.seen") == 0) { out->number = f.seen_at; return word(f.seen, out); }
    if (strcmp(entity, "room.opening") == 0) { out->number = f.level; return true; }
    CHECK(false, entity);
    return false;
}
static int s_blocks, s_left = -1;   /* mémoire prise ; s_left : combien de demandes réussissent encore */
static void *take(size_t size) { if (s_left == 0) return NULL; if (s_left > 0) s_left--; s_blocks++; return calloc(1, size); }
static void give(void *memory) { s_blocks--; free(memory); }
static oic_host_t s_host = { .abi = OIC_PLUGIN_ABI, .firmware = "demo", .value = value, .alloc = take, .release = give };

const oic_plugin_t *oic_display_entry(const oic_host_t *host);
static const oic_plugin_t *p;
static bool show(uint32_t now) { d.sends = 0; d.lights = 0; return p->show(now); }
static void same(const char *what) {
    uint8_t copy[sizeof d.ram];
    CHECK(p->copy(copy) && memcmp(copy, d.ram, sizeof copy) == 0, what);
}
/* La vue montrée se reconnaît à la hauteur de sa barre : alert 6, order 8, rest 4. */
static int height(void) { int n = 0; for (int y = 0; y < H; y++) n += d.ram[2 * y * W] || d.ram[2 * y * W + 1]; return n; }
enum { REST = 4, ALERT = 6, ORDER = 8 };
#define SHOWS(now, view, percent, what) do { CHECK(show(now) && d.light == (percent) && (!(percent) || height() == (view)), what); } while (0)

static void drawing(void) {
    uint8_t copy[sizeof d.ram], black[sizeof d.ram] = { 0 };
    memset(d.ram, 0xEE, sizeof d.ram);
    d.light = -1;
    CHECK(p->start() && d.starts == 1 && s_blocks == 0 && !p->copy(copy), "rien de pris ni de montré avant la première image");
    CHECK(show(SECOND) && d.sends == 3 && d.light == 100, "tout part la première fois");
    CHECK(d.dark_when_sent, "la dalle s'allume une fois l'image arrivée");
    same("la dalle montre ce que le moteur a dessiné");
    CHECK(show(SECOND + 500) && d.sends == 0 && d.lights == 0, "rien de changé : rien n'est envoyé");
    f.level = 80;
    CHECK(show(2 * SECOND) && d.sends == 1, "une seule bande change : une seule part");
    same("après un changement");
    d.broken = true;
    f.level = 10;
    CHECK(!show(3 * SECOND), "une panne se dit");
    CHECK(p->copy(copy) && memcmp(copy, black, sizeof black) == 0, "on ne sait plus ce qu'elle montre");
    d.broken = false;
    memset(d.ram, 0xEE, sizeof d.ram);
    CHECK(show(4 * SECOND) && d.sends == 3, "après une panne, tout repart");
    same("après une panne");
    CHECK(show(700 * SECOND) && d.light == 0 && d.sends == 0, "éteinte : rien à envoyer");
    CHECK(p->copy(copy) && memcmp(copy, black, sizeof black) == 0, "éteinte, elle ne montre rien");
    p->stop();
    CHECK(d.stops == 1 && s_blocks == 0 && !p->copy(copy), "arrêtée : la colle endormie, la mémoire rendue");
}

static void turns(void) {
    const uint32_t t = 0u - 5 * SECOND;   /* l'horloge fait le tour pendant l'essai */
    CHECK(p->start(), "repart");
    SHOWS(t, REST, 100, "la vue de repos");
    f.seen = "14:32"; f.seen_at = 7;
    SHOWS(t + 1 * SECOND, ORDER, 100, "un changement donne son tour à une vue");
    SHOWS(t + 10 * SECOND, ORDER, 100, "elle le garde");
    SHOWS(t + 11 * SECOND, REST, 100, "puis le rend");
    f.seen = "il y a 1 min";
    SHOWS(t + 12 * SECOND, REST, 100, "une date qui se redit autrement n'est pas un changement");
    f.seen_at = 8;
    SHOWS(t + 13 * SECOND, ORDER, 100, "le même événement, une seconde fois");
    f.state = "running";
    SHOWS(t + 30 * SECOND, ORDER, 100, "tant que la condition est vraie");
    f.alarm = OIC_ON;
    SHOWS(t + 31 * SECOND, ALERT, 100, "la première de la liste passe devant");
    f.alarm = OIC_OFF;
    SHOWS(t + 32 * SECOND, ORDER, 100, "sans « for_s », elle rend son tour aussitôt");
    f.state = "idle";
    SHOWS(t + 33 * SECOND, ORDER, 100, "la durée part de la fin de la condition");
    SHOWS(t + 41 * SECOND, ORDER, 100, "et dure");
    SHOWS(t + 42 * SECOND, REST, 100, "puis s'arrête");
    p->stop();
}

static void sleeps(void) {
    f.seen = NULL; f.seen_at = 0;
    const uint32_t t = 0u - 2 * MINUTE;
    CHECK(p->start(), "repart");
    SHOWS(t, REST, 100, "vive au départ");
    SHOWS(t + 59 * SECOND, REST, 100, "une minute");
    SHOWS(t + 1 * MINUTE, REST, 20, "puis atténuée");
    SHOWS(t + 10 * MINUTE - 1, REST, 20, "dix minutes");
    SHOWS(t + 10 * MINUTE, REST, 0, "puis éteinte");
    f.alarm = OIC_ON;
    SHOWS(t + 11 * MINUTE, ALERT, 100, "une alarme la rallume");
    SHOWS(t + 90 * MINUTE, ALERT, 100, "et la garde vive");
    f.alarm = OIC_OFF;
    SHOWS(t + 91 * MINUTE, REST, 0, "l'alarme passée, elle se rendort");
    f.state = "running";
    SHOWS(t + 92 * MINUTE, ORDER, 20, "en marche, elle reste lisible");
    f.state = "idle";
    f.level = 33;
    SHOWS(t + 200 * MINUTE, REST, 100, "une valeur surveillée change : vive");
    SHOWS(t + 201 * MINUTE, REST, 20, "et ainsi de suite");
    SHOWS(t + 230 * MINUTE, REST, 0, "éteinte");
    SHOWS(t + 200 * MINUTE + 5 * SECOND, REST, 0, "50 jours plus tard, l'horloge a fait le tour : elle le reste");
    p->stop();
}

static float kept(int which) { float v[4] = { -1, -1, -1, -1 }; CHECK(p->read(v), "réglages illisibles"); return v[which]; }
enum { LIGHT, DIM_AFTER, DIM, OFF_AFTER };
static void settings(void) {
    const uint32_t t = 5 * SECOND;
    CHECK(p->start() && kept(LIGHT) == 100 && kept(DIM_AFTER) == 1 && kept(DIM) == 20 && kept(OFF_AFTER) == 10, "ceux de display.yaml au départ");
    CHECK(p->write(LIGHT, 60) && p->write(DIM_AFTER, 5) && p->write(DIM, 10) && p->write(OFF_AFTER, 0) && kept(LIGHT) == 60 && kept(OFF_AFTER) == 0, "changés, et relus");
    SHOWS(t, REST, 60, "la luminosité choisie");
    SHOWS(t + 5 * MINUTE - 1, REST, 60, "jusqu'au moment choisi");
    SHOWS(t + 5 * MINUTE, REST, 10, "puis l'atténuée choisie");
    SHOWS(t + 5000 * MINUTE, REST, 10, "zéro : jamais éteinte");
    SHOWS(t + 2 * SECOND, REST, 10, "et toujours atténuée quand l'horloge a fait le tour");
    CHECK(p->write(DIM_AFTER, 0), "jamais atténuée");
    SHOWS(t + 6000 * MINUTE, REST, 60, "changer un réglage la rallume");
    SHOWS(t + 9000 * MINUTE, REST, 60, "zéro : jamais atténuée");
    CHECK(p->write(DIM_AFTER, 1) && p->write(DIM, 80), "atténuée plus vive que vive");
    SHOWS(t + 9001 * MINUTE, REST, 60, "rallumée");
    SHOWS(t + 9003 * MINUTE, REST, 60, "l'atténuée ne dépasse pas la vive");
    f.alarm = OIC_ON;
    CHECK(p->write(LIGHT, 0) && show(t + 9004 * MINUTE) && d.light == 0, "éteinte par l'utilisateur, même pendant une alarme");
    f.alarm = OIC_OFF;
    CHECK(!p->write(LIGHT, 101) && !p->write(LIGHT, -1) && !p->write(LIGHT, 0.0f / 0.0f) && !p->write(4, 5) && kept(LIGHT) == 0, "hors bornes : refusé");
    p->stop();
    CHECK(p->start() && kept(LIGHT) == 100, "une remise en marche repart de ceux du pilote");
    p->stop();
}

static void refusals(void) {
    CHECK(p->start(), "repart");
    for (int n = 0; n < 9; n++) {   /* chaque demande de mémoire, refusée à son tour */
        s_left = n;
        const bool ok = p->show(SECOND);
        s_left = -1;
        CHECK(ok || s_blocks == 0, "sans mémoire : tout est rendu");
        if (ok) { CHECK(n > 5, "une demande refusée est passée inaperçue"); break; }
        CHECK(n < 8, "jamais assez de mémoire");
    }
    p->stop();
    s_host.firmware = "unknown";
    CHECK(p->start() && !show(SECOND), "un firmware sans vue : dit, pas inventé");
    p->stop();
    CHECK(s_blocks == 0, "rien n'est perdu");
}

int main(void) {
    p = oic_display_entry(&s_host);
    CHECK(p->kind == OIC_KIND_DISPLAY && p->window && p->show && p->copy, "la colle, et ce qui s'y ajoute");
    drawing();
    turns();
    sleeps();
    settings();
    refusals();
    if (!s_fail) puts("Écran entier : OK");
    return s_fail;
}

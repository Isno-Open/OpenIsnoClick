#include <math.h>
#include <stdio.h>
#include <string.h>

#include "oic_send.h"

static int fail;
#define CHECK(ok, what) do { if (!(ok)) { printf("FAUX : %s (ligne %d)\n", what, __LINE__); fail = 1; } } while (0)

int main(void) {
    oic_send_t s, r;
    char text[OIC_SEND_TEXT_MAX];
    oic_send_default(&s, "ambient6-click", 30);
    const oic_sent_t never = { 0 }, last = { .value = 500, .at_ms = 100000, .ever = true };
#define DUE(v, after) oic_send_due(&s, "illuminance", OIC_KIND_NUMBER, &last, v, 100000 + (after))
    CHECK(oic_send_due(&s, "illuminance", OIC_KIND_NUMBER, &never, 500, 5), "la première part");
    CHECK(!DUE(900, 2000) && !DUE(900, 28000), "sans seuil, rien avant l'heure");
    CHECK(DUE(500, 29500) && DUE(500, 30000), "à l'heure, même inchangée, même un peu en avance");
    CHECK(oic_send_pace_ms(&s, 30) == 0, "le rythme du pilote suffit");

    CHECK(oic_send_set_change(&s, "illuminance", "100"), "un seuil");
    CHECK(!DUE(599, 2000) && DUE(600, 2000) && DUE(400, 2000) && !DUE(401, 2000), "dans les deux sens");
    CHECK(!oic_send_due(&s, "autre", OIC_KIND_NUMBER, &last, 900, 102000), "le seuil d'une autre mesure ne vaut pas");
    CHECK(oic_send_pace_ms(&s, 30) == OIC_SEND_WATCH_MS, "un seuil se surveille");
    CHECK(oic_send_set_change(&s, "illuminance", "0") && !DUE(900, 2000) && oic_send_pace_ms(&s, 30) == 0, "0 le coupe");

    const oic_sent_t off = { .value = 0, .at_ms = 100000, .ever = true };
    CHECK(oic_send_due(&s, "motion", OIC_KIND_BINARY, &off, 1, 100500) && !oic_send_due(&s, "motion", OIC_KIND_BINARY, &off, 0, 100500), "un mouvement part tout de suite");

    CHECK(oic_send_set_every(&s, "10") && s.every_s == 10 && oic_send_pace_ms(&s, 30) == 10000, "plus vite que le pilote");
    CHECK(oic_send_set_every(&s, "2") && oic_send_set_every(&s, "3600") && oic_send_pace_ms(&s, 30) == 0, "les bornes");
    const char *const bad[] = { "", "1", "3601", "-5", "2.5", "nan", "inf", "0x10", "10 ", "1e3", "5.5.5", "99999999999999" };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(!oic_send_set_every(&s, bad[i]) && s.every_s == 3600, bad[i]);
    CHECK(!oic_send_set_change(&s, "illuminance", "-1") && !oic_send_set_change(&s, "illuminance", "nan") && !oic_send_set_change(&s, "illuminance", "1000001")
          && !oic_send_set_change(&s, "", "1") && !oic_send_set_change(&s, "un_nom_beaucoup_trop_long", "1"), "seuils refusés");

    CHECK(oic_send_set_change(&s, "illuminance", "0.5") && oic_send_set_change(&s, "humidity", "0") && oic_send_set_change(&s, "temperature", "1000000"), "trois mesures");
    CHECK(oic_send_print(&s, text, sizeof text) && strcmp(text, "ambient6-click;3600;illuminance=0.500,temperature=1000000.000") == 0, "écrit");
    CHECK(oic_send_parse(&r, text) && strcmp(r.id, s.id) == 0 && r.every_s == 3600 && oic_send_change(&r, "illuminance") == 0.5f && oic_send_change(&r, "temperature") == 1000000 && oic_send_change(&r, "humidity") == 0, "relu");
    oic_send_default(&r, "x", 7);
    const char *const broken[] = { "", "a", "a;30", ";30;", "a;1;", "a;30;b", "a;30;b=", "a;30;=1", "a;30;b,c=1", "a;30;b=1,,c=1", "a;30;b=x" };
    for (size_t i = 0; i < sizeof broken / sizeof *broken; i++) CHECK(!oic_send_parse(&r, broken[i]) && r.every_s == 7, broken[i]);

    /* Plein : tous les noms au plus long tiennent, un de plus est refusé. */
    oic_send_default(&s, "trente-et-un-caracteres-au-plus", 3600);
    for (int i = 0; i < OIC_SEND_MAX; i++) {
        char slug[OIC_SLUG_MAX];
        snprintf(slug, sizeof slug, "%022d%d", 0, i);
        CHECK(oic_send_set_change(&s, slug, "1000000"), "huit mesures");
    }
    CHECK(!oic_send_set_change(&s, "neuvieme", "1") && oic_send_print(&s, text, sizeof text) && oic_send_parse(&r, text) && r.count == OIC_SEND_MAX, "plein, et relu");
    CHECK(!oic_send_print(&s, text, 40), "trop petit");
    if (!fail) puts("envoi : OK");
    return fail;
}

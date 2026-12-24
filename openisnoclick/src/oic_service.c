/* Voir oic_service.h. */
#include "oic_service.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/lock.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "oic_place.h"
#include "oic_send.h"

bool oic_choice_ok(const char *choice) {
    const size_t n = choice ? strlen(choice) : 0;
    return n && n < OIC_ID_MAX && strspn(choice, "abcdefghijklmnopqrstuvwxyz0123456789-") == n;
}

#if !OIC_HAS_PLACE   /* pas de Click possible : ni tableau, ni tâche, ni annonce */

void oic_service_apply(const oic_service_host_t *host, const char *choice, bool place_taken) { (void)host; (void)choice; (void)place_taken; }
void oic_service_announce(void) {}
bool oic_service_message(const char *topic, size_t topic_len, const char *data, size_t len) { (void)topic; (void)topic_len; (void)data; (void)len; return false; }
bool oic_service_order(const char *slug, const char *value) { (void)slug; (void)value; return false; }
bool oic_service_send(const char *slug, const char *value) { (void)slug; (void)value; return false; }
char *oic_service_status_json(void) { return strdup("{\"choice\":\"" OIC_NONE "\",\"state\":\"off\",\"values\":[]}"); }
char *oic_service_catalog_json(void) { return NULL; }
char *oic_service_catalog(void) { return NULL; }
char *oic_service_catalog_known(void) { return NULL; }

#else

#define ONLINE         "online"
#define OFFLINE        "offline"
#define UNKNOWN        "None"        /* pour Home Assistant : pas de valeur */
#define MEASURES_MAX   8              /* le schéma en refuse davantage */
#define NVS_ANNOUNCED  "click_ha"
#define NVS_SETTINGS   "click_set"   /* les réglages d'écran : « off_after=5,screen=60 » */
#define NVS_SEND       "click_send"  /* quand envoyer les mesures (oic_send.h) */
#define SETTINGS_MAX   (MEASURES_MAX * (OIC_SLUG_MAX + 4))
#define ANNOUNCED_MAX  (2 * MEASURES_MAX * OIC_ITEM_MAX)   /* celles de la Click, et celles d'une autre encore à effacer */
#define STATUS_MAX     3200
#define CATALOG_STEP   2048
#define CATALOG_STACK  8192           /* une poignée de main TLS */

static const char *TAG = "click";
static const char *const STATE_NAME[] = {
    [OIC_STATE_OFF] = "off", [OIC_STATE_MISSING] = "missing", [OIC_STATE_WAITING] = "waiting",
    [OIC_STATE_NO_ROOM] = "no_room", [OIC_STATE_FETCHING] = "fetching", [OIC_STATE_RUNNING] = "running",
};

static const oic_service_host_t *s_host;
/* Les entités de la mise en marche s_run (oic_info ; 0 : aucune) et le réglage, sous s_mux : écrits et lus par des tâches différentes. */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static oic_measure_t s_measures[MEASURES_MAX];
static int s_count;
static oic_sent_t s_sent[MEASURES_MAX];   /* le dernier envoi de chacune, au même rang */
static oic_send_t s_send;
static uint32_t s_period_s;               /* le rythme du pilote ; 0 : rien ne se mesure */
static uint32_t s_run;
static char s_choice[OIC_ID_MAX] = OIC_NONE;
static bool s_place_taken;

static int measures(oic_measure_t out[MEASURES_MAX]) {
    portENTER_CRITICAL(&s_mux);
    const int n = s_count;
    memcpy(out, s_measures, sizeof s_measures);
    portEXIT_CRITICAL(&s_mux);
    return n;
}

static oic_measure_t measure(const oic_entity_t *e, float value) {
    oic_measure_t m = { .kind = e->kind, .precision = e->precision, .category = e->category, .value = value };
    oic_slug(e->name, m.slug, sizeof m.slug);
    strlcpy(m.label, e->label_fr, sizeof m.label);
    strlcpy(m.label_en, e->label_en, sizeof m.label_en);
    strlcpy(m.unit, e->unit, sizeof m.unit);
    strlcpy(m.device_class, e->device_class, sizeof m.device_class);
    strlcpy(m.state_class, e->state_class, sizeof m.state_class);
    return m;
}
_Static_assert(OIC_SEND_MAX == MEASURES_MAX, "un seuil par mesure");
static void send_load(const oic_click_t *click, oic_send_t *send) {
    char text[OIC_SEND_TEXT_MAX];
    size_t size = sizeof text;
    nvs_handle_t h;
    const bool open = nvs_open(s_host->nvs_namespace, NVS_READONLY, &h) == ESP_OK;
    const bool ok = open && nvs_get_str(h, NVS_SEND, text, &size) == ESP_OK && oic_send_parse(send, text) && strcmp(send->id, click->id) == 0;
    if (open) nvs_close(h);
    if (!ok) oic_send_default(send, click->id, click->period_s);
}
/* Une mise en marche : toutes ses mesures d'un coup, encore sans valeur. Annoncées une à une, les suivantes passeraient
 * pour parties, et Home Assistant oublierait leurs réglages. */
static void adopt(const oic_click_t *click, uint32_t run) {
    oic_measure_t *all = malloc(sizeof(oic_measure_t[MEASURES_MAX]));
    if (!all) return;   /* la prochaine mesure réessaiera */
    const int n = click->entity_count < MEASURES_MAX ? (int)click->entity_count : MEASURES_MAX;
    for (int i = 0; i < n; i++) all[i] = measure(&click->entities[i], NAN);
    oic_send_t send;
    send_load(click, &send);
    portENTER_CRITICAL(&s_mux);
    memcpy(s_measures, all, sizeof(oic_measure_t[n]));
    memset(s_sent, 0, sizeof s_sent);
    s_send = send;
    s_period_s = click->period_s;
    s_count = n;
    s_run = run;
    portEXIT_CRITICAL(&s_mux);
    free(all);
    if (click->period_s) oic_read_pace(oic_send_pace_ms(&send, click->period_s));
}

static void on_value(const oic_click_t *click, const oic_entity_t *e, float value) {
    oic_info_t info;
    /* Seule cette tâche change s_run pendant qu'une Click tourne. Une autre version du pilote est une autre mise en marche. */
    if (oic_info(&info) && info.run != s_run) adopt(click, info.run);
    const oic_measure_t m = measure(e, value);
    int i = 0;
    portENTER_CRITICAL(&s_mux);
    while (i < s_count && strcmp(s_measures[i].slug, m.slug) != 0) i++;
    const bool known = i < s_count, news = known && isnan(s_measures[i].value) != isnan(value);
    if (known) s_measures[i].value = value;
    /* Une entité qui se commande dit toujours son état ; une mesure, quand l'utilisateur le veut. */
    const int64_t now_ms = esp_timer_get_time() / 1000;
    const bool due = known && !isnan(value) && (news || oic_takes_orders(m.kind) || oic_send_due(&s_send, m.slug, m.kind, &s_sent[i], value, now_ms));
    if (due) s_sent[i] = (oic_sent_t){ .value = value, .at_ms = now_ms, .ever = true };
    portEXIT_CRITICAL(&s_mux);
    if (!known) return;
    /* Apparue ou disparue : l'annonce complète, par le firmware. Sinon, la seule mesure. */
    if (news) { s_host->announce_soon(); return; }
    oic_box_t box;
    char topic[OIC_TOPIC_MAX], text[OIC_TEXT_MAX];
    if (!due || !s_host->box(&box) || !oic_ha_topic(&box, m.slug, topic, sizeof topic)) return;
    oic_value_text(&m, text, sizeof text);
    s_host->publish(topic, text);
}
static bool order(const char *slug, const char *data, size_t len) {
    int i = 0;
    uint32_t kind = OIC_KIND_NUMBER;
    float value;
    portENTER_CRITICAL(&s_mux);
    while (i < s_count && strcmp(s_measures[i].slug, slug) != 0) i++;
    if (i < s_count) kind = s_measures[i].kind;
    const bool known = i < s_count;
    const uint32_t run = s_run;
    portEXIT_CRITICAL(&s_mux);
    return known && oic_ha_order_value(kind, data, len, &value) && oic_order(run, (uint32_t)i, value);
}
bool oic_service_order(const char *slug, const char *value) { return order(slug, value, strlen(value)); }
bool oic_service_message(const char *topic, size_t topic_len, const char *data, size_t len) {
    oic_box_t box;
    char slug[OIC_SLUG_MAX];
    if (!s_host || !s_host->box(&box) || !oic_ha_order_slug(&box, topic, topic_len, slug, sizeof slug)) return false;
    if (!order(slug, data, len)) ESP_LOGW(TAG, "ordre refusé : %s", slug);
    return true;
}
bool oic_service_send(const char *slug, const char *value) {
    char text[OIC_SEND_TEXT_MAX];
    nvs_handle_t h;
    portENTER_CRITICAL(&s_mux);
    oic_send_t send = s_send;
    const uint32_t period_s = s_period_s, run = s_run;
    int i = 0;
    while (i < s_count && strcmp(s_measures[i].slug, slug) != 0) i++;
    const bool number = i < s_count && s_measures[i].kind == OIC_KIND_NUMBER;
    portEXIT_CRITICAL(&s_mux);
    if (!run || !period_s || (*slug ? !number || !oic_send_set_change(&send, slug, value) : !oic_send_set_every(&send, value))) return false;
    if (!oic_send_print(&send, text, sizeof text) || nvs_open(s_host->nvs_namespace, NVS_READWRITE, &h) != ESP_OK) return false;
    const bool kept = nvs_set_str(h, NVS_SEND, text) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    portENTER_CRITICAL(&s_mux);
    const bool same = kept && run == s_run;   /* une autre mise en marche a relu le réglage elle-même */
    if (same) s_send = send;
    portEXIT_CRITICAL(&s_mux);
    if (same) oic_read_pace(oic_send_pace_ms(&send, period_s));
    return kept;
}
static void on_change(void) { s_host->announce_soon(); }
/* Les réglages d'un écran, les mêmes quel que soit l'écran branché. Une seule clef : la NVS des boîtiers est petite. */
static bool settings_load(char list[SETTINGS_MAX]) {
    nvs_handle_t h;
    size_t size = SETTINGS_MAX;
    list[0] = 0;
    if (nvs_open(s_host->nvs_namespace, NVS_READONLY, &h) != ESP_OK) return false;
    const bool ok = nvs_get_str(h, NVS_SETTINGS, list, &size) == ESP_OK;
    nvs_close(h);
    if (!ok) list[0] = 0;
    return ok;
}
static void keep(const oic_entity_t *e, float value) {
    char slug[OIC_SLUG_MAX], before[SETTINGS_MAX], after[SETTINGS_MAX];
    nvs_handle_t h;
    oic_slug(e->name, slug, sizeof slug);
    settings_load(before);
    if (!oic_setting_put(before, slug, value, after, sizeof after) || nvs_open(s_host->nvs_namespace, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_str(h, NVS_SETTINGS, after) != ESP_OK || nvs_commit(h) != ESP_OK) ESP_LOGW(TAG, "réglage %s non retenu", slug);
    nvs_close(h);
}
static bool recall(const oic_entity_t *e, float *value) {
    char slug[OIC_SLUG_MAX], list[SETTINGS_MAX];
    oic_slug(e->name, slug, sizeof slug);
    return settings_load(list) && oic_setting_get(list, slug, value);
}

void oic_service_apply(const oic_service_host_t *host, const char *choice, bool place_taken) {
    static oic_host_calls_t calls = { .on_value = on_value, .on_change = on_change, .keep = keep, .recall = recall };
    if (!oic_choice_ok(choice)) choice = OIC_AUTO;
    if (s_host && !strcmp(choice, s_choice) && place_taken == s_place_taken) return;
    oic_stop();
    s_host = host;
    calls.get = host->get;
    calls.value = host->value;
    portENTER_CRITICAL(&s_mux);
    s_count = 0;
    s_run = 0;
    s_period_s = 0;
    strlcpy(s_choice, choice, sizeof s_choice);
    s_place_taken = place_taken;
    portEXIT_CRITICAL(&s_mux);
    if (!place_taken && strcmp(choice, OIC_NONE) != 0) {
        const esp_err_t e = oic_start(choice, &calls);
        if (e != ESP_OK && e != ESP_ERR_NOT_SUPPORTED) ESP_LOGE(TAG, "%s : %s", choice, esp_err_to_name(e));
    }
    host->announce_soon();
}

/* Ce que Home Assistant connaît déjà. */
static void announced_load(char *list) {
    char stored[ANNOUNCED_MAX] = "";
    nvs_handle_t h;
    size_t n = sizeof stored;
    list[0] = 0;
    if (nvs_open(s_host->nvs_namespace, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_str(h, NVS_ANNOUNCED, stored, &n) != ESP_OK) stored[0] = 0;
    nvs_close(h);
    oic_list_upgrade(stored, list, ANNOUNCED_MAX);
}
static void announced_save(const char *list) {
    nvs_handle_t h;
    if (nvs_open(s_host->nvs_namespace, NVS_READWRITE, &h) != ESP_OK) return;
    if (list[0]) nvs_set_str(h, NVS_ANNOUNCED, list);
    else nvs_erase_key(h, NVS_ANNOUNCED);
    nvs_commit(h);
    nvs_close(h);
}

typedef struct {
    oic_box_t box;
    oic_info_t info;
    oic_measure_t m[MEASURES_MAX];
    char topic[OIC_TOPIC_MAX], config[OIC_CONFIG_MAX], text[OIC_TEXT_MAX], item[OIC_ITEM_MAX], before[ANNOUNCED_MAX], after[ANNOUNCED_MAX];
} announce_t;

void oic_service_announce(void) {
    announce_t *a = s_host ? calloc(1, sizeof *a) : NULL;   /* sans mémoire, Home Assistant garde l'annonce d'avant */
    if (!a || !s_host->box(&a->box)) { free(a); return; }
    announced_load(a->before);
    const int n = measures(a->m);
    const bool up = oic_info(&a->info), running = up && n > 0;
    /* Effacer une annonce fait oublier à Home Assistant les réglages de l'entité : seulement si l'utilisateur a retiré
     * la Click, ou si une AUTRE est branchée. Débranchée, elle devient indisponible. */
    const bool removed = s_place_taken || !strcmp(s_choice, OIC_NONE);
    for (int i = 0; running && i < n; i++) {
        if (!oic_ha_config_topic(&a->box, oic_ha_component(a->m[i].kind), a->m[i].slug, a->topic, sizeof a->topic)
            || !oic_ha_config(&a->box, a->info.name, a->info.mpn, &a->m[i], a->config, sizeof a->config)
            || !oic_item(a->m[i].kind, a->m[i].slug, a->item, sizeof a->item) || !oic_list_add(a->after, sizeof a->after, a->item)) continue;
        s_host->publish(a->topic, a->config);
    }
    if (running || removed) {
        for (const char *at = a->before; oic_list_next(&at, a->item, sizeof a->item);) {
            if (oic_list_has(a->after, a->item)) continue;
            char split[OIC_ITEM_MAX];
            strcpy(split, a->item);
            const char *slug = oic_item_split(split);
            if (!slug) continue;
            bool kept = false;   /* le même nom, d'une autre nature : sa valeur sert encore, seule l'ancienne annonce part */
            for (int i = 0; running && i < n; i++) kept = kept || strcmp(a->m[i].slug, slug) == 0;
            const bool gone = oic_ha_config_topic(&a->box, split, slug, a->topic, sizeof a->topic) && s_host->publish(a->topic, "")
                              && (kept || (oic_ha_topic(&a->box, slug, a->topic, sizeof a->topic) && s_host->publish(a->topic, "")));
            if (!gone) oic_list_add(a->after, sizeof a->after, a->item);   /* à refaire */
        }
        if (strcmp(a->before, a->after) != 0) announced_save(a->after);
    }
    /* Un boîtier qui n'a jamais eu de Click ne publie rien. */
    if ((running || a->before[0]) && oic_ha_topic(&a->box, NULL, a->topic, sizeof a->topic))
        s_host->publish(a->topic, removed ? "" : running ? ONLINE : OFFLINE);
    for (int i = 0; running && i < n; i++) {
        if (!oic_ha_topic(&a->box, a->m[i].slug, a->topic, sizeof a->topic)) continue;
        if (isnan(a->m[i].value)) strcpy(a->text, UNKNOWN);   /* l'ancienne valeur, retenue par le broker, ne vaut plus */
        else oic_value_text(&a->m[i], a->text, sizeof a->text);
        if (!s_host->publish(a->topic, a->text) || isnan(a->m[i].value)) continue;
        portENTER_CRITICAL(&s_mux);   /* Home Assistant a celle-ci : c'est d'elle que part le prochain écart */
        if (a->info.run == s_run) s_sent[i] = (oic_sent_t){ .value = a->m[i].value, .at_ms = esp_timer_get_time() / 1000, .ever = true };
        portEXIT_CRITICAL(&s_mux);
    }
    free(a);
}

char *oic_service_status_json(void) {
    oic_measure_t *m = malloc(sizeof(oic_measure_t[MEASURES_MAX]));
    oic_json_t j = { malloc(STATUS_MAX), STATUS_MAX, 0 };
    oic_info_t info;
    if (!m || !j.out) { free(m); free(j.out); return NULL; }
    const int n = measures(m);
    const bool running = oic_info(&info);
    portENTER_CRITICAL(&s_mux);
    const oic_send_t send = s_send;
    const bool measuring = running && s_run == info.run && s_period_s;
    portEXIT_CRITICAL(&s_mux);
    char number[OIC_TEXT_MAX];
    bool first = true;
    oic_json_raw(&j, "{");
    oic_json_field(&j, "choice", s_choice);
    oic_json_field(&j, "state", STATE_NAME[oic_state()]);
    if (running) { oic_json_field(&j, "id", info.id); oic_json_field(&j, "name", info.name); }
    if (measuring) { snprintf(number, sizeof number, "%u", (unsigned)send.every_s); oic_json_field(&j, "send_every", number); }
    oic_json_raw(&j, ",\"values\":[");
    for (int i = 0; running && i < n; i++) {
        char text[OIC_TEXT_MAX];
        if (isnan(m[i].value)) continue;
        oic_value_text(&m[i], text, sizeof text);
        oic_json_raw(&j, first ? "{" : ",{");
        first = false;
        oic_json_field(&j, "label", m[i].label);
        oic_json_field(&j, "label_en", m[i].label_en);
        oic_json_field(&j, "value", text);
        oic_json_field(&j, "unit", m[i].unit);
        if (oic_takes_orders(m[i].kind)) {
            oic_json_field(&j, "order", m[i].slug);
            oic_json_field(&j, "kind", oic_ha_component(m[i].kind));
        } else if (measuring && m[i].kind == OIC_KIND_NUMBER) {
            snprintf(number, sizeof number, "%.7g", (double)oic_send_change(&send, m[i].slug));
            oic_json_field(&j, "slug", m[i].slug);
            oic_json_field(&j, "send_change", number);
        }
        oic_json_raw(&j, "}");
    }
    oic_json_raw(&j, "]}");
    free(m);
    if (oic_json_ok(&j)) return j.out;
    free(j.out);
    return NULL;
}

typedef struct { oic_json_t j; bool first, full; SemaphoreHandle_t done; bool ok; } catalog_t;
static void add_offer(const oic_offer_t *o, void *ctx) {
    catalog_t *c = ctx;
    if ((o->display && !s_host->value) || c->full) return;
    if (c->j.cap - c->j.used < sizeof(oic_offer_t) * 2) {
        char *grown = realloc(c->j.out, c->j.cap + CATALOG_STEP);
        if (!grown) { c->full = true; return; }
        c->j.out = grown;
        c->j.cap += CATALOG_STEP;
    }
    oic_json_raw(&c->j, c->first ? "{" : ",{");
    c->first = false;
    oic_json_field(&c->j, "id", o->id);
    oic_json_field(&c->j, "name", o->name);
    oic_json_raw(&c->j, "}");
}
static void catalog_task(void *arg) {
    catalog_t *c = arg;
    oic_json_raw(&c->j, "{\"clicks\":[");
    c->ok = oic_each_offer(s_host->get, add_offer, c);
    oic_json_raw(&c->j, "]}");
    c->ok = c->ok && oic_json_ok(&c->j);
    xSemaphoreGive(c->done);
    vTaskDelete(NULL);
}
static _lock_t s_reading;     /* une lecture à la fois : quelques secondes */
static _lock_t s_known_lock;  /* s_known, le temps d'une copie */
static char *s_known;         /* la dernière liste lue */

static char *read_catalog(void) {
    if (!s_host) return NULL;
    catalog_t c = { .j = { malloc(CATALOG_STEP), CATALOG_STEP, 0 }, .first = true, .done = xSemaphoreCreateBinary() };
    if (c.j.out && c.done && xTaskCreate(catalog_task, "click_cat", CATALOG_STACK, &c, 3, NULL) == pdPASS) xSemaphoreTake(c.done, portMAX_DELAY);
    if (c.done) vSemaphoreDelete(c.done);
    if (!c.ok) { free(c.j.out); return NULL; }   /* la liste d'avant reste */
    char *copy = strdup(c.j.out);
    _lock_acquire(&s_known_lock);
    char *old = s_known;
    if (copy) s_known = copy;
    _lock_release(&s_known_lock);
    if (copy) free(old);
    return c.j.out;
}
char *oic_service_catalog_known(void) {
    _lock_acquire(&s_known_lock);
    char *copy = s_known ? strdup(s_known) : NULL;
    _lock_release(&s_known_lock);
    return copy;
}
char *oic_service_catalog_json(void) {
    _lock_acquire(&s_reading);
    char *list = read_catalog();
    _lock_release(&s_reading);
    return list;
}
char *oic_service_catalog(void) {
    _lock_acquire(&s_reading);   /* une lecture en cours, celle du démarrage par exemple : attendre la sienne */
    char *list = oic_service_catalog_known();
    if (!list) list = read_catalog();
    _lock_release(&s_reading);
    return list;
}

#endif

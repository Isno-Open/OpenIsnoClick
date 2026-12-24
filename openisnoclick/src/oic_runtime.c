/* Voir oic_runtime.h. */
#include "oic_runtime.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oic.h"   /* engendré : OIC_PIN_GPIOS, OIC_BOARD_PINS, OIC_MAX_MA_* */
#include "oic_plugin.h"

#define RELEASES "https://github.com/Isno-Open/OpenIsnoClick/releases/latest/download/"
/* Un index par contrat : une Click publiée pour un firmware plus récent n'y est pas. */
#define INDEX_URL RELEASES "index-4.txt"
_Static_assert(OIC_PLUGIN_ABI == 4, "INDEX_URL suit le contrat");

typedef struct { oic_on_offer_t on_offer; void *ctx; } filter_t;
static void keep_fitting(const oic_offer_t *o, void *ctx) {
    const filter_t *f = ctx;
    if (o->abi == OIC_PLUGIN_ABI && oic_offer_fits(o, OIC_BOARD_PINS, OIC_MAX_MA_3V3, OIC_MAX_MA_5V)) f->on_offer(o, f->ctx);
}
static bool feed(const char *data, size_t len, void *ix) { return oic_index_feed(ix, data, len); }

bool oic_each_offer(oic_get_t get, oic_on_offer_t on_offer, void *ctx) {
    filter_t f = { on_offer, ctx };
    oic_index_t *ix = malloc(sizeof *ix);
    if (!ix) return false;
    oic_index_begin(ix, keep_fitting, &f);
    bool ok = get(INDEX_URL, feed, ix) && oic_index_end(ix);
    free(ix);
    return ok;
}

#include "sdkconfig.h"
#if !CONFIG_IDF_TARGET_ESP32S3 || OIC_BOARD_PINS == 0   /* les pilotes sont compilés pour l'ESP32-S3 (oic_loader.c) */

esp_err_t oic_start(const char *id, const oic_host_calls_t *calls) { (void)id; (void)calls; return ESP_ERR_NOT_SUPPORTED; }
void oic_stop(void) {}
void oic_network_ready(void) {}
void oic_read_soon(void) {}
void oic_read_pace(uint32_t ms) { (void)ms; }
oic_state_t oic_state(void) { return OIC_STATE_OFF; }
bool oic_order(uint32_t run, uint32_t entity, float value) { (void)run; (void)entity; (void)value; return false; }
bool oic_info(oic_info_t *out) { (void)out; return false; }
uint8_t *oic_screen_copy(uint16_t *width, uint16_t *height) { (void)width; (void)height; return NULL; }

#else

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "oic_loader.h"
#include "oic_store.h"

static const char *TAG = "click";

#define I2C_HZ           100000
#define I2C_TIMEOUT_MS   50
#define SPI_CHUNK        4092
#define TASK_STACK       8192   /* la signature (PSA) et le HTTPS de l'hôte */
#define TASK_PRIORITY    3
/* Mesures qu'une Click rend au plus en une lecture : le schéma en refuse davantage. */
#define VALUES_MAX       8
/* Une lecture ratée peut être un parasite ; trois de suite, la Click est partie. */
#define READ_FAILS_MAX   3
/* Une Click absente se cherche plus souvent qu'elle ne se lit : on vient sans doute de l'enfoncer. */
#define SEARCH_PERIOD_MS 5000
/* Une Click qui ne fait que recevoir des ordres : le temps entre deux « es-tu toujours là ? ». */
#define PRESENCE_MS      60000
#define SOON_US          (1500 * 1000ll)   /* entre deux lectures demandées : moins que le rythme d'une page qui relit toutes les 2 s */
/* Le PWM des pilotes : les derniers du LEDC, les firmwares prennent leurs LED depuis les premiers. */
#define PWM_TIMER        LEDC_TIMER_3
#define PWM_CHANNEL      LEDC_CHANNEL_7
#define PWM_BITS         LEDC_TIMER_10_BIT
#define RETRY_US         (60 * 1000000ll)              /* index ou pilote pas venu : une minute avant de redemander */
#define INDEX_LIFE_US    (24 * 3600 * 1000000ll)       /* l'index se relit chaque jour : Click et versions nouvelles */

/* Ce qu'on garde de l'index : de quoi reconnaître une Click et prendre son pilote. */
typedef struct { char *id; uint32_t size; uint16_t mask, value; uint8_t address, reg; bool newer; } known_t;

static struct {
    char wanted[OIC_ID_MAX];
    oic_host_calls_t calls;
    const oic_plugin_t *plugin;        /* le pilote chargé, qu'il serve ou non */
    const oic_click_t *click;          /* sa déclaration, en flash */
    known_t *known;
    size_t known_count;
    int64_t index_at, retry_at;        /* 0 : jamais lu ; pas d'attente */
    i2c_master_bus_handle_t i2c;
    i2c_master_dev_handle_t dev;
    uint8_t dev_address;
    spi_host_device_t spi_host;
    bool spi_bus;
    spi_device_handle_t spi;
    uint32_t pins_used;
    int pwm_pin;                       /* oic_pin_t, -1 : aucun. Un seul à la fois, comme sur le mikroBUS */
    uint32_t pwm_hz;
    float orders[VALUES_MAX];          /* demandés, sous s_mux ; NAN : rien à faire */
    float done_orders[VALUES_MAX];     /* en vigueur ; seule la tâche y touche */
    TaskHandle_t task;
    SemaphoreHandle_t done;
    volatile bool stopping, online;
    volatile bool soon;                /* oic_read_soon */
    volatile uint32_t pace_ms;         /* oic_read_pace */
    bool live;                         /* le pilote a démarré et n'a pas été arrêté, même si sa carte ne répond plus */
    bool started;                      /* vient de se mettre en marche : lire tout de suite */
    volatile oic_state_t state;
} s;
/* Réveille la tâche : un arrêt, un ordre, le réseau. Jamais détruit : un ordre peut arriver d'une autre tâche au moment où
 * la Click s'arrête, et un réveil pour rien ne coûte qu'un tour. */
static SemaphoreHandle_t s_wake;
/* Pendant qu'un écran se dessine, se copie ou s'arrête. Jamais détruit non plus. */
static SemaphoreHandle_t s_draw;
/* La Click en marche, et les ordres qu'elle attend, pour les autres tâches : la déclaration d'origine disparaît avec son pilote. */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static oic_info_t s_info;
static bool s_info_ok;

static const int GPIOS[OIC_PIN_COUNT] = OIC_PIN_GPIOS;

/* --- Ce que le pilote reçoit ------------------------------------------------------------------------- */

static bool attach(uint8_t address) {
    if (!s.i2c) return false;
    if (s.dev && s.dev_address == address) return true;
    if (s.dev) { i2c_master_bus_rm_device(s.dev); s.dev = NULL; }
    i2c_device_config_t dev = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = address, .scl_speed_hz = I2C_HZ };
    s.dev_address = address;
    return i2c_master_bus_add_device(s.i2c, &dev, &s.dev) == ESP_OK;
}
/* Le pilote ne parle qu'à la puce de sa Click : une autre adresse est refusée. */
static bool h_i2c(uint8_t address, const uint8_t *tx, size_t tx_len, uint8_t *rx, size_t rx_len) {
    if (!s.click || address != s.click->i2c_address || !attach(address)) return false;
    if (tx_len && rx_len) return i2c_master_transmit_receive(s.dev, tx, tx_len, rx, rx_len, I2C_TIMEOUT_MS) == ESP_OK;
    if (rx_len) return i2c_master_receive(s.dev, rx, rx_len, I2C_TIMEOUT_MS) == ESP_OK;
    return i2c_master_transmit(s.dev, tx, tx_len, I2C_TIMEOUT_MS) == ESP_OK;
}
static void h_delay_us(uint32_t us) {
    const uint32_t tick_us = 1000000u / configTICK_RATE_HZ;
    if (us < tick_us) esp_rom_delay_us(us);
    else vTaskDelay(us / tick_us + 2);   /* +1 : l'arrondi ; +1 : le tick déjà entamé */
}
static bool h_spi_setup(uint32_t hz, uint8_t mode) {
    static const spi_host_device_t HOSTS[] = { SPI3_HOST, SPI2_HOST };   /* le premier que le firmware n'emploie pas */
    if (GPIOS[OIC_PIN_SCK] < 0) return false;
    for (size_t i = 0; !s.spi_bus && i < sizeof HOSTS / sizeof HOSTS[0]; i++) {
        const spi_bus_config_t bus = { .sclk_io_num = GPIOS[OIC_PIN_SCK], .miso_io_num = GPIOS[OIC_PIN_MISO], .mosi_io_num = GPIOS[OIC_PIN_MOSI],
                                       .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = SPI_CHUNK };
        s.spi_host = HOSTS[i];
        s.spi_bus = spi_bus_initialize(s.spi_host, &bus, SPI_DMA_CH_AUTO) == ESP_OK;
    }
    if (!s.spi_bus) return false;
    if (s.spi) { spi_bus_remove_device(s.spi); s.spi = NULL; }
    const spi_device_interface_config_t dev = { .clock_speed_hz = (int)hz, .mode = mode, .spics_io_num = -1, .queue_size = 1 };
    return spi_bus_add_device(s.spi_host, &dev, &s.spi) == ESP_OK;
}
static bool h_spi(const uint8_t *tx, uint8_t *rx, size_t len) {
    for (size_t at = 0; s.spi && at < len; at += SPI_CHUNK) {
        const size_t part = len - at < SPI_CHUNK ? len - at : SPI_CHUNK;
        spi_transaction_t t = { .length = part * 8, .tx_buffer = tx ? tx + at : NULL, .rx_buffer = rx ? rx + at : NULL };
        if (spi_device_transmit(s.spi, &t) != ESP_OK) return false;
    }
    return s.spi != NULL;
}
static bool pin(oic_pin_t p, gpio_mode_t mode) {
    if ((unsigned)p >= OIC_PIN_COUNT || GPIOS[p] < 0) return false;
    const gpio_config_t c = { .pin_bit_mask = 1ull << GPIOS[p], .mode = mode };
    s.pins_used |= 1u << p;
    return gpio_config(&c) == ESP_OK;
}
static void h_pin_output(oic_pin_t p, bool level) {
    if ((unsigned)p >= OIC_PIN_COUNT || GPIOS[p] < 0) return;
    gpio_set_level(GPIOS[p], level);   /* avant de la mettre en sortie : pas d'impulsion */
    if (!(s.pins_used & 1u << p)) pin(p, GPIO_MODE_INPUT_OUTPUT);
}
static void h_pin_input(oic_pin_t p) { pin(p, GPIO_MODE_INPUT); s.pins_used &= ~(1u << p); }
static bool h_pin_read(oic_pin_t p) { return (unsigned)p < OIC_PIN_COUNT && GPIOS[p] >= 0 && gpio_get_level(GPIOS[p]); }
static bool h_pwm(oic_pin_t p, uint32_t hz, float duty) {
    if ((unsigned)p >= OIC_PIN_COUNT || GPIOS[p] < 0 || (s.pwm_pin >= 0 && s.pwm_pin != (int)p)) return false;
    if (!hz) {
        if (s.pwm_pin == (int)p) { ledc_stop(LEDC_LOW_SPEED_MODE, PWM_CHANNEL, 0); s.pwm_pin = -1; s.pwm_hz = 0; }
        s.pins_used &= ~(1u << p);   /* le LEDC tenait la broche : la reprendre */
        h_pin_output(p, false);
        return true;
    }
    if (s.pwm_pin < 0 || s.pwm_hz != hz) {
        const ledc_timer_config_t t = { .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = PWM_BITS, .timer_num = PWM_TIMER, .freq_hz = hz, .clk_cfg = LEDC_AUTO_CLK };
        const ledc_channel_config_t c = { .gpio_num = GPIOS[p], .speed_mode = LEDC_LOW_SPEED_MODE, .channel = PWM_CHANNEL, .timer_sel = PWM_TIMER };
        if (ledc_timer_config(&t) != ESP_OK || ledc_channel_config(&c) != ESP_OK) return false;
        s.pwm_pin = p;
        s.pwm_hz = hz;
        s.pins_used |= 1u << p;
    }
    const uint32_t top = 1u << PWM_BITS;
    return ledc_set_duty(LEDC_LOW_SPEED_MODE, PWM_CHANNEL, (uint32_t)(duty * (float)top + 0.5f)) == ESP_OK && ledc_update_duty(LEDC_LOW_SPEED_MODE, PWM_CHANNEL) == ESP_OK;
}
/* Pour un écran : la valeur d'une de nos entités. Le firmware donne un rang ; le pilote reçoit le mot, qui ne bouge pas
 * quand une liste s'allonge. */
static bool h_value(const char *entity, oic_value_t *out) {
    *out = (oic_value_t){ 0 };
    for (size_t i = 0; s.calls.value && i < OIC_FIRMWARE_ENTITY_COUNT; i++) {
        const oic_entity_t *e = &OIC_FIRMWARE_ENTITIES[i];
        if (strcmp(e->name, entity) != 0) continue;
        if (!s.calls.value(entity, out)) return false;
        if (e->kind == OIC_KIND_BINARY) strcpy(out->text, out->number != 0 ? OIC_ON : OIC_OFF);
        if (e->kind != OIC_KIND_ENUM) return true;
        if (!(out->number >= 0 && out->number < e->value_count)) return false;
        strlcpy(out->text, e->values[(size_t)out->number], sizeof out->text);
        return true;
    }
    return false;
}
static void *h_alloc(size_t size) { return calloc(1, size); }
static const oic_host_t HOST = {
    .abi = OIC_PLUGIN_ABI, .i2c = h_i2c, .spi_setup = h_spi_setup, .spi = h_spi, .pin_output = h_pin_output, .pin_input = h_pin_input,
    .pin_read = h_pin_read, .delay_us = h_delay_us, .pwm = h_pwm, .firmware = OIC_FIRMWARE, .value = h_value, .alloc = h_alloc, .release = free,
};

/* --- Reconnaître ------------------------------------------------------------------------------------- */

static bool automatic(void) { return strcmp(s.wanted, OIC_AUTO) == 0; }

static bool answers(uint8_t address) { return s.i2c && i2c_master_probe(s.i2c, address, I2C_TIMEOUT_MS) == ESP_OK; }
/* La puce qui répond à cette adresse a-t-elle cette signature ? Rien n'est écrit, et une adresse muette ne coûte
 * qu'un essai, sans erreur au journal. */
static bool signature(uint8_t address, uint8_t reg, uint16_t mask, uint16_t value) {
    uint8_t b[2];
    return answers(address) && attach(address)
        && i2c_master_transmit_receive(s.dev, &reg, 1, b, sizeof b, I2C_TIMEOUT_MS) == ESP_OK && ((b[0] | b[1] << 8) & mask) == value;
}
/* La Click du pilote chargé est-elle celle qu'on veut, et là ? */
static bool present(void) {
    const oic_click_t *c = s.click;
    if (!c || (automatic() ? !c->id_mask : strcmp(c->id, s.wanted) != 0)) return false;
    if (c->id_mask) return signature(c->i2c_address, c->id_register, c->id_mask, c->id_value);
    return !c->i2c_address || answers(c->i2c_address);
}

/* --- L'index et le pilote ------------------------------------------------------------------------------ */

static void forget_index(void) {
    for (size_t i = 0; i < s.known_count; i++) free(s.known[i].id);
    free(s.known);
    s.known = NULL;
    s.known_count = 0;
}
static void keep(const oic_offer_t *o, void *ctx) {
    (void)ctx;
    if ((o->display && !s.calls.value) || !(automatic() ? o->id_mask && o->i2c_address : strcmp(o->id, s.wanted) == 0)) return;
    known_t *grown = realloc(s.known, (s.known_count + 1) * sizeof *grown);
    if (!grown) return;
    s.known = grown;
    known_t *k = &s.known[s.known_count];
    uint32_t slot;
    oic_image_t im = { 0 };
    const bool here = s.click && strcmp(s.click->id, o->id) == 0 && oic_store_slot(&slot)
                      && esp_flash_read(oic_store_flash(), &im, slot, sizeof im) == ESP_OK;
    *k = (known_t){ .id = strdup(o->id), .size = o->size, .mask = o->id_mask, .value = o->id_value, .address = o->i2c_address,
                    .reg = o->id_register, .newer = here && strncmp(im.version, o->version, sizeof im.version) != 0 };
    if (k->id) s.known_count++;
}
/* L'index du jour est-il là ? Le lit s'il le faut et si le réseau le permet. */
static bool index_ready(void) {
    const int64_t now = esp_timer_get_time();
    if (s.index_at && now - s.index_at < INDEX_LIFE_US) return true;
    if (!s.online || now < s.retry_at) return s.index_at != 0;   /* celui d'hier vaut mieux que rien */
    forget_index();
    s.index_at = 0;
    if (oic_each_offer(s.calls.get, keep, NULL)) {
        s.index_at = esp_timer_get_time();
        ESP_LOGI(TAG, "index lu : %u Click à chercher", (unsigned)s.known_count);
    } else {
        s.retry_at = esp_timer_get_time() + RETRY_US;
        ESP_LOGW(TAG, "index des pilotes illisible, nouvel essai dans une minute");
    }
    return s.index_at != 0;
}

static void set_state(oic_state_t state) {
    if (s.state == state) return;
    s.state = state;
    if (s.calls.on_change) s.calls.on_change();
}
static void load(void) {
    uint32_t slot;
    s.plugin = NULL;
    s.click = NULL;
    if (!oic_store_slot(&slot) || oic_loader_open(slot, NULL, &HOST, &s.plugin, &s.click) != ESP_OK) return;
    const oic_plugin_t *p = s.plugin;
    const bool sensor = p->kind == OIC_KIND_SENSOR && (p->read || p->write) && s.click->entity_count <= VALUES_MAX;
    const bool screen = p->kind == OIC_KIND_DISPLAY && p->show && p->copy && s.click->entity_count <= VALUES_MAX && s.click->width && s.click->height && s.calls.value;
    if (p->start && p->stop && (sensor || screen)) return;
    s.plugin = NULL;
    s.click = NULL;
}
/* Les mesures de la Click en marche ne valent plus rien : le dire tant que sa déclaration est lisible. */
static void withdraw(void) {
    if (!s_info_ok) return;
    for (size_t i = 0; i < s.click->entity_count; i++) s.calls.on_value(s.click, &s.click->entities[i], NAN);
    portENTER_CRITICAL(&s_mux);
    s_info_ok = false;
    portEXIT_CRITICAL(&s_mux);
}
/* Éteint et endort la Click, qu'elle réponde encore ou non : à faire avant de lâcher son pilote. */
static void halt(void) {
    xSemaphoreTake(s_draw, portMAX_DELAY);
    if (s.live) s.plugin->stop();
    s.live = false;
    xSemaphoreGive(s_draw);
}
static bool store(const char *data, size_t len, void *ctx) { (void)ctx; return !s.stopping && oic_store_write(data, len); }
static bool fetch(known_t *k) {
    char url[sizeof RELEASES + OIC_ID_MAX + 8];
    snprintf(url, sizeof url, RELEASES "%s.oicp", k->id);
    withdraw();
    halt();
    set_state(OIC_STATE_FETCHING);
    ESP_LOGI(TAG, "téléchargement du pilote %s", k->id);
    s.plugin = NULL;   /* sa place va être effacée */
    s.click = NULL;
    const bool ok = oic_store_begin(k->size) && s.calls.get(url, store, NULL) && oic_store_end();
    if (ok) load();
    if (s.click && strcmp(s.click->id, k->id) == 0) { k->newer = false; return true; }
    ESP_LOGW(TAG, "pilote %s : pas venu entier, ou refusé", k->id);
    s.index_at = 0;   /* une publication a pu passer entre l'index et le pilote : relire l'index d'abord */
    s.retry_at = esp_timer_get_time() + RETRY_US;
    return false;
}

/* --- La vie de la Click ---------------------------------------------------------------------------------- */

static bool screen(void) { return s.plugin->show != NULL; }
/* Les réglages d'un écran : ceux du pilote, sauf ceux que l'utilisateur a changés. Un relais, lui, repart éteint. */
static void restore(float *set) {
    if (!s.plugin->read || !s.plugin->write) return;   /* un pilote d'écran 1.3.0 n'en a pas */
    s.plugin->read(set);
    for (size_t i = 0; s.calls.recall && i < s.click->entity_count; i++) {
        float v;
        if (s.calls.recall(&s.click->entities[i], &v) && s.plugin->write((uint32_t)i, v)) set[i] = v;
    }
}
static void run(void) {
    halt();   /* perdue puis retrouvée : son écran repart de zéro */
    if (!s.plugin->start()) { set_state(OIC_STATE_MISSING); return; }
    s.live = true;
    ESP_LOGI(TAG, "%s en marche", s.click->name);
    portENTER_CRITICAL(&s_mux);
    strlcpy(s_info.id, s.click->id, sizeof s_info.id);
    strlcpy(s_info.name, s.click->name, sizeof s_info.name);
    strlcpy(s_info.mpn, s.click->mpn, sizeof s_info.mpn);
    if (!++s_info.run) s_info.run = 1;
    s_info_ok = true;
    for (int i = 0; i < VALUES_MAX; i++) { s.orders[i] = NAN; s.done_orders[i] = 0; }   /* un ordre d'avant ne vaut plus */
    portEXIT_CRITICAL(&s_mux);
    s.started = true;
    set_state(OIC_STATE_RUNNING);
    float set[VALUES_MAX] = { 0 };   /* le pilote démarre tout éteint : le dire */
    if (screen()) restore(set);
    for (size_t i = 0; i < s.click->entity_count; i++) {
        if (!oic_takes_orders(s.click->entities[i].kind)) continue;
        s.done_orders[i] = set[i];
        s.calls.on_value(s.click, &s.click->entities[i], set[i]);
    }
}
/* Les ordres reçus : le dernier de chaque entité. Raté, l'état annoncé reste celui d'avant. */
static void obey(void) {
    for (size_t i = 0; s.plugin->write && i < s.click->entity_count; i++) {
        portENTER_CRITICAL(&s_mux);
        float v = s.orders[i];
        s.orders[i] = NAN;
        portEXIT_CRITICAL(&s_mux);
        if (isnan(v)) continue;
        if (screen()) v = roundf(v);   /* un réglage est retenu à l'unité : ce qui s'applique est ce qui est retenu */
        const bool done = s.plugin->write((uint32_t)i, v);
        if (done && screen() && s.calls.keep && v != s.done_orders[i]) s.calls.keep(&s.click->entities[i], v);
        if (done) s.done_orders[i] = v;
        else ESP_LOGW(TAG, "%s : ordre refusé", s.click->entities[i].name);
        s.calls.on_value(s.click, &s.click->entities[i], s.done_orders[i]);
    }
}
/* Mettre à jour un pilote éteint ce qu'il commande : jamais pendant que quelque chose marche. */
static bool all_off(void) {
    for (size_t i = 0; !screen() && i < s.click->entity_count; i++) if (s.done_orders[i] != 0) return false;
    return true;
}
static void lost(void) {
    ESP_LOGW(TAG, "%s ne répond plus", s.click->name);
    withdraw();
    set_state(OIC_STATE_MISSING);
}
static void search(void) {
    uint32_t slot;
    if (present()) { run(); return; }          /* son pilote est déjà là : sans réseau */
    if (!oic_store_slot(&slot)) { set_state(OIC_STATE_NO_ROOM); return; }
    if (!index_ready()) { set_state(OIC_STATE_WAITING); return; }
    for (size_t i = 0; i < s.known_count; i++) {
        known_t *k = &s.known[i];
        if (s.click && strcmp(s.click->id, k->id) == 0 && !k->newer) continue;   /* chargé, et absent : vu plus haut */
        if (k->mask ? !signature(k->address, k->reg, k->mask, k->value)
                    : k->address && !answers(k->address)) continue;
        if (!s.online || esp_timer_get_time() < s.retry_at) { set_state(OIC_STATE_WAITING); return; }
        if (fetch(k) && present()) run();
        else set_state(OIC_STATE_WAITING);
        return;
    }
    set_state(OIC_STATE_MISSING);
}
/* Une version plus récente du pilote en marche ? Prise aussitôt ; ratée, la recherche la reprend. */
static void update(void) {
    if (!all_off() || !index_ready() || !s.online || esp_timer_get_time() < s.retry_at) return;
    for (size_t i = 0; i < s.known_count; i++) {
        known_t *k = &s.known[i];
        if (!k->newer || strcmp(k->id, s.click->id) != 0) continue;
        if (fetch(k) && present()) run();
        else set_state(OIC_STATE_WAITING);
        return;
    }
}

/* Lit la Click, ou redessine son écran ; à défaut, vérifie qu'elle est là. Faux : raté. */
static bool visit(float *values) {
    if (screen()) {
        xSemaphoreTake(s_draw, portMAX_DELAY);
        const bool ok = s.plugin->show((uint32_t)(esp_timer_get_time() / 1000));
        xSemaphoreGive(s_draw);
        return ok;
    }
    return s.plugin->read ? s.plugin->read(values) : !s.click->i2c_address || answers(s.click->i2c_address);
}
static int64_t visit_period_us(void) {
    return (screen() ? OIC_SHOW_MS : s.plugin->read ? s.click->period_s * 1000ll : PRESENCE_MS) * 1000ll;
}

static void task(void *arg) {
    (void)arg;
    float values[VALUES_MAX];
    int fails = 0;
    int64_t read_at = 0;   /* un ordre réveille la tâche : il n'avance pas la prochaine lecture */
    int64_t visited = 0;
    load();
    while (!s.stopping) {
        if (s.state != OIC_STATE_RUNNING) search();
        else { obey(); update(); }   /* l'ordre d'abord : une mise à jour oublierait ceux qui attendent */
        if (s.started) { s.started = false; fails = 0; read_at = 0; }
        if (s.state == OIC_STATE_RUNNING) obey();
        const int64_t now = esp_timer_get_time();
        const bool due = s.state == OIC_STATE_RUNNING && now >= read_at;
        const bool readable = s.state == OIC_STATE_RUNNING && !screen() && s.plugin->read;
        const int64_t pace = readable ? s.pace_ms * 1000ll : 0;
        const bool asked = readable && ((s.soon && now - visited >= SOON_US) || (pace && now - visited >= pace));
        s.soon = false;
        if (due || asked) {
            visited = now;
            if (due) read_at = now + visit_period_us();   /* une lecture demandée ne décale pas le rythme */
            if (visit(values)) {
                fails = 0;
                for (size_t i = 0; s.plugin->read && i < s.click->entity_count; i++)
                    if (!oic_takes_orders(s.click->entities[i].kind)) s.calls.on_value(s.click, &s.click->entities[i], values[i]);
            } else if (due && ++fails >= READ_FAILS_MAX) {   /* demandées, elles se suivent de trop près pour dire la carte perdue */
                lost();
            }
        }
        int64_t next = read_at;
        if (pace && visited + pace < next) next = visited + pace;
        const int64_t left_ms = s.state == OIC_STATE_RUNNING ? (next - esp_timer_get_time()) / 1000 : SEARCH_PERIOD_MS;
        xSemaphoreTake(s_wake, pdMS_TO_TICKS(left_ms > 0 ? left_ms : 1));
    }
    halt();
    xSemaphoreGive(s.done);
    vTaskDelete(NULL);
}

static void release(void) {
    const bool online = s.online;
    portENTER_CRITICAL(&s_mux);   /* d'abord : plus aucun ordre n'est accepté */
    s_info_ok = false;
    portEXIT_CRITICAL(&s_mux);
    if (s.dev) i2c_master_bus_rm_device(s.dev);
    if (s.i2c) i2c_del_master_bus(s.i2c);
    if (s.spi) spi_bus_remove_device(s.spi);
    if (s.spi_bus) spi_bus_free(s.spi_host);
    if (s.pwm_pin >= 0) ledc_stop(LEDC_LOW_SPEED_MODE, PWM_CHANNEL, 0);
    for (int p = 0; p < OIC_PIN_COUNT; p++) if (s.pins_used & 1u << p) gpio_reset_pin(GPIOS[p]);
    forget_index();
    if (s.done) vSemaphoreDelete(s.done);
    portENTER_CRITICAL(&s_mux);
    memset(&s, 0, sizeof s);
    portEXIT_CRITICAL(&s_mux);
    s.pwm_pin = -1;
    s.online = online;
}

void oic_stop(void) {
    if (!s.task) return;
    s.stopping = true;
    xSemaphoreGive(s_wake);
    xSemaphoreTake(s.done, portMAX_DELAY);
    release();
}

esp_err_t oic_start(const char *id, const oic_host_calls_t *calls) {
    if (!id || strlen(id) >= sizeof s.wanted || !calls->get || !calls->on_value) return ESP_ERR_INVALID_ARG;
    oic_stop();
    strcpy(s.wanted, id);
    s.pwm_pin = -1;
    s.calls = *calls;
    s.state = OIC_STATE_MISSING;
    esp_err_t e = ESP_OK;
#ifdef OIC_I2C_SDA
    const i2c_master_bus_config_t bus = {
        .i2c_port = -1, .sda_io_num = OIC_I2C_SDA, .scl_io_num = OIC_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,   /* en plus des rappels de la carte */
    };
    e = i2c_new_master_bus(&bus, &s.i2c);
#endif
    if (e == ESP_OK && (!(s.done = xSemaphoreCreateBinary()) || (!s_wake && !(s_wake = xSemaphoreCreateBinary())) || (!s_draw && !(s_draw = xSemaphoreCreateMutex())))) e = ESP_ERR_NO_MEM;
    if (e == ESP_OK && xTaskCreate(task, "click", TASK_STACK, NULL, TASK_PRIORITY, &s.task) != pdPASS) e = ESP_ERR_NO_MEM;
    if (e != ESP_OK) { ESP_LOGE(TAG, "%s : %s", id, esp_err_to_name(e)); s.task = NULL; release(); }
    return e;
}

void oic_network_ready(void) {
    s.online = true;
    if (s.state == OIC_STATE_WAITING && s_wake) xSemaphoreGive(s_wake);
}
void oic_read_soon(void) {
    if (s.state != OIC_STATE_RUNNING) return;
    s.soon = true;
    xSemaphoreGive(s_wake);
}
void oic_read_pace(uint32_t ms) {
    s.pace_ms = ms;
    if (s_wake) xSemaphoreGive(s_wake);
}
bool oic_order(uint32_t run, uint32_t entity, float value) {
    portENTER_CRITICAL(&s_mux);
    const bool ok = s_info_ok && run == s_info.run && entity < VALUES_MAX && !isnan(value);
    if (ok) s.orders[entity] = value;
    portEXIT_CRITICAL(&s_mux);
    if (ok) xSemaphoreGive(s_wake);
    return ok;
}
uint8_t *oic_screen_copy(uint16_t *width, uint16_t *height) {
    uint8_t *image = NULL;
    if (!s_draw) return NULL;
    xSemaphoreTake(s_draw, portMAX_DELAY);
    if (s.live && s.plugin->copy) {
        *width = s.click->width;
        *height = s.click->height;
        image = malloc(2u * s.click->width * s.click->height);
        if (image && !s.plugin->copy(image)) { free(image); image = NULL; }
    }
    xSemaphoreGive(s_draw);
    return image;
}
oic_state_t oic_state(void) { return s.state; }
bool oic_info(oic_info_t *out) {
    portENTER_CRITICAL(&s_mux);
    const bool ok = s_info_ok;
    *out = s_info;
    portEXIT_CRITICAL(&s_mux);
    return ok;
}

#endif

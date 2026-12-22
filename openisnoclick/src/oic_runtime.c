/* Voir oic_runtime.h. */
#include "oic_runtime.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "oic_loader.h"

const oic_click_t *oic_click_find(const char *id) {
#if OIC_CLICK_COUNT > 0
    for (size_t i = 0; id && i < OIC_CLICK_COUNT; i++)
        if (strcmp(OIC_CLICKS[i].id, id) == 0) return &OIC_CLICKS[i];
#else
    (void)id;
#endif
    return NULL;
}

bool oic_click_detectable(const oic_click_t *click) { return click && click->id_mask && click->i2c_address; }

#ifndef OIC_I2C_SDA   /* carte sans bus I2C jusqu'au mikroBUS : aucune Click à lire */

esp_err_t oic_start(const char *id, oic_on_value_t on_value, void *ctx) {
    (void)id; (void)on_value; (void)ctx;
    return ESP_ERR_NOT_FOUND;
}
void oic_stop(void) {}
void oic_set_driver_slot(uint32_t flash_addr) { (void)flash_addr; }
void oic_driver_ready(void) {}
oic_state_t oic_state(void) { return OIC_STATE_OFF; }
const oic_click_t *oic_current(void) { return NULL; }

#else

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "click";

#define I2C_HZ          100000
#define I2C_TIMEOUT_MS  50
#define TASK_STACK      6144   /* la vérification de la signature (PSA) */
#define TASK_PRIORITY   3
/* Mesures qu'une Click rend au plus en une lecture. */
#define VALUES_MAX      8
/* Une lecture ratée peut être un parasite ; trois de suite, la Click est partie. */
#define READ_FAILS_MAX  3
/* Une Click absente se cherche plus souvent qu'elle ne se lit : on vient sans doute de l'enfoncer. */
#define SEARCH_PERIOD_MS 5000
/* En détection, il n'y a souvent rien à trouver : on n'occupe pas le bus pour autant. */
#define DETECT_PERIOD_MS 30000

static struct {
    bool detect;                /* OIC_AUTO : click se découvre */
    const oic_click_t *volatile click;
    const oic_plugin_t *plugin;
    oic_on_value_t on_value;
    void *ctx;
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    TaskHandle_t task;
    SemaphoreHandle_t done, wake;   /* wake : un arrêt demandé, ou un pilote arrivé */
    volatile bool stopping;
    volatile oic_state_t state;
} s;

static uint32_t s_slot;
static bool s_has_slot;
void oic_set_driver_slot(uint32_t flash_addr) { s_slot = flash_addr; s_has_slot = true; }
void oic_driver_ready(void) { if (s.wake) xSemaphoreGive(s.wake); }

/* Ce que le pilote reçoit. Il ne parle qu'à la puce de sa Click : une autre adresse est refusée. */
static bool h_i2c(uint8_t address, const uint8_t *tx, size_t tx_len, uint8_t *rx, size_t rx_len) {
    if (!s.dev || !s.click || address != s.click->i2c_address) return false;
    if (tx_len && rx_len) return i2c_master_transmit_receive(s.dev, tx, tx_len, rx, rx_len, I2C_TIMEOUT_MS) == ESP_OK;
    if (rx_len) return i2c_master_receive(s.dev, rx, rx_len, I2C_TIMEOUT_MS) == ESP_OK;
    return i2c_master_transmit(s.dev, tx, tx_len, I2C_TIMEOUT_MS) == ESP_OK;
}
static void h_delay_us(uint32_t us) {
    const uint32_t tick_us = 1000000u / configTICK_RATE_HZ;
    if (us < tick_us) esp_rom_delay_us(us);
    else vTaskDelay(us / tick_us + 2);   /* +1 : l'arrondi ; +1 : le tick déjà entamé */
}
/* Les capteurs n'ont que l'I2C. Le SPI et les broches viendront avec l'écran ; d'ici là, refusés sans planter. */
static bool h_spi_setup(uint32_t hz, uint8_t mode) { (void)hz; (void)mode; return false; }
static bool h_spi(const uint8_t *tx, uint8_t *rx, size_t len) { (void)tx; (void)rx; (void)len; return false; }
static void h_pin_output(oic_pin_t pin, bool level) { (void)pin; (void)level; }
static void h_pin_input(oic_pin_t pin) { (void)pin; }
static bool h_pin_read(oic_pin_t pin) { (void)pin; return false; }
static const oic_host_t HOST = { OIC_PLUGIN_ABI, h_i2c, h_spi_setup, h_spi, h_pin_output, h_pin_input, h_pin_read, h_delay_us };

/* Adresse la puce de cette Click. */
static bool attach(const oic_click_t *click) {
    if (s.dev) { i2c_master_bus_rm_device(s.dev); s.dev = NULL; }
    i2c_device_config_t dev = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = click->i2c_address, .scl_speed_hz = I2C_HZ };
    return i2c_master_bus_add_device(s.bus, &dev, &s.dev) == ESP_OK;
}
/* Quelqu'un répond-il à cette adresse ? Sans registre lu ni erreur au journal quand il n'y a personne. */
static bool answers(const oic_click_t *click) { return i2c_master_probe(s.bus, click->i2c_address, I2C_TIMEOUT_MS) == ESP_OK; }

/* OIC_AUTO : la Click dont la signature correspond. Rien n'est écrit, et son pilote n'est pas nécessaire. */
static void detect(void) {
    for (size_t i = 0; i < OIC_CLICK_COUNT; i++) {
        const oic_click_t *c = &OIC_CLICKS[i];
        uint8_t b[2];
        if (c->entity_count > VALUES_MAX || !oic_click_detectable(c) || !answers(c) || !attach(c)) continue;
        if (i2c_master_transmit_receive(s.dev, &c->id_register, 1, b, sizeof b, I2C_TIMEOUT_MS) != ESP_OK) continue;
        if (((b[0] | b[1] << 8) & c->id_mask) != c->id_value) continue;
        ESP_LOGI(TAG, "%s reconnue", c->name);
        s.click = c;
        return;
    }
}

/* Le pilote de la Click trouvée. Faux : à télécharger, ou refusé (oic_loader.h dit pourquoi au journal). */
static bool load(void) {
    if (s.plugin) return true;
    if (!s_has_slot || oic_loader_open(s_slot, s.click->id, &HOST, &s.plugin) != ESP_OK) return false;
    if (s.plugin->kind == OIC_KIND_SENSOR && s.plugin->start && s.plugin->read && s.plugin->stop) return true;
    s.plugin = NULL;
    return false;
}

static void lost(void) {
    if (s.state == OIC_STATE_RUNNING) {
        ESP_LOGW(TAG, "%s ne répond plus", s.click->name);
        for (size_t i = 0; i < s.click->entity_count; i++) s.on_value(&s.click->entities[i], NAN, s.ctx);
    }
    s.state = OIC_STATE_MISSING;
    s.plugin = NULL;
    if (s.detect) s.click = NULL;   /* la suivante sera peut-être une autre */
}

static void search(void) {
    if (s.detect && !s.click) detect();
    if (!s.click || !answers(s.click)) {
        s.state = OIC_STATE_MISSING;
        if (s.detect) { s.click = NULL; s.plugin = NULL; }
        return;
    }
    if (!load()) { s.state = OIC_STATE_NO_DRIVER; return; }
    if (!s.plugin->start()) { s.state = OIC_STATE_MISSING; return; }
    ESP_LOGI(TAG, "%s en marche, lue toutes les %u s", s.click->name, s.click->period_s);
    s.state = OIC_STATE_RUNNING;
}

static void task(void *arg) {
    (void)arg;
    float values[VALUES_MAX];
    int fails = 0;
    while (!s.stopping) {
        if (s.state != OIC_STATE_RUNNING) { search(); fails = 0; }
        if (s.state == OIC_STATE_RUNNING) {
            if (s.plugin->read(values)) {
                fails = 0;
                for (size_t i = 0; i < s.click->entity_count; i++) s.on_value(&s.click->entities[i], values[i], s.ctx);
            } else if (++fails >= READ_FAILS_MAX) {
                lost();
            }
        }
        uint32_t ms = s.state == OIC_STATE_RUNNING ? s.click->period_s * 1000u : s.click ? SEARCH_PERIOD_MS : DETECT_PERIOD_MS;
        xSemaphoreTake(s.wake, pdMS_TO_TICKS(ms));
    }
    if (s.state == OIC_STATE_RUNNING) s.plugin->stop();
    xSemaphoreGive(s.done);
    vTaskDelete(NULL);
}

static void release(void) {
    if (s.dev) i2c_master_bus_rm_device(s.dev);
    if (s.bus) i2c_del_master_bus(s.bus);
    if (s.done) vSemaphoreDelete(s.done);
    if (s.wake) vSemaphoreDelete(s.wake);
    memset(&s, 0, sizeof s);
}

void oic_stop(void) {
    if (!s.task) return;
    s.stopping = true;
    xSemaphoreGive(s.wake);
    xSemaphoreTake(s.done, portMAX_DELAY);
    release();
}

esp_err_t oic_start(const char *id, oic_on_value_t on_value, void *ctx) {
    const bool detect = id && strcmp(id, OIC_AUTO) == 0;
    const oic_click_t *click = oic_click_find(id);
    if (!detect && (!click || !click->i2c_address || click->entity_count > VALUES_MAX)) return ESP_ERR_NOT_FOUND;
    oic_stop();
    s.detect = detect; s.click = click; s.on_value = on_value; s.ctx = ctx;
    s.state = OIC_STATE_MISSING;
    i2c_master_bus_config_t bus = {
        .i2c_port = -1, .sda_io_num = OIC_I2C_SDA, .scl_io_num = OIC_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,   /* en plus des rappels de la carte */
    };
    esp_err_t e = i2c_new_master_bus(&bus, &s.bus);
    if (e == ESP_OK && click && !attach(click)) e = ESP_FAIL;
    if (e == ESP_OK && (!(s.done = xSemaphoreCreateBinary()) || !(s.wake = xSemaphoreCreateBinary()))) e = ESP_ERR_NO_MEM;
    if (e == ESP_OK && xTaskCreate(task, "click", TASK_STACK, NULL, TASK_PRIORITY, &s.task) != pdPASS) e = ESP_ERR_NO_MEM;
    if (e != ESP_OK) { ESP_LOGE(TAG, "%s : %s", id, esp_err_to_name(e)); s.task = NULL; release(); }
    return e;
}

oic_state_t oic_state(void) { return s.state; }
const oic_click_t *oic_current(void) { return s.click; }

#endif

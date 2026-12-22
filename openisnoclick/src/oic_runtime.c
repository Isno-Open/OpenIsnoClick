/* Voir oic_runtime.h. */
#include "oic_runtime.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "oic_driver.h"

const oic_click_t *oic_click_find(const char *id) {
#if OIC_CLICK_COUNT > 0
    for (size_t i = 0; id && i < OIC_CLICK_COUNT; i++)
        if (strcmp(OIC_CLICKS[i].id, id) == 0) return &OIC_CLICKS[i];
#else
    (void)id;
#endif
    return NULL;
}

#ifndef OIC_I2C_SDA   /* carte sans bus I2C jusqu'au mikroBUS : aucune Click à lire */

esp_err_t oic_start(const char *id, oic_on_value_t on_value, void *ctx) {
    (void)id; (void)on_value; (void)ctx;
    return ESP_ERR_NOT_FOUND;
}
void oic_stop(void) {}
oic_state_t oic_state(void) { return OIC_STATE_OFF; }

#else

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "click";

#define I2C_HZ          100000
#define I2C_TIMEOUT_MS  50
#define TASK_STACK      3072
#define TASK_PRIORITY   3
/* Une lecture ratée peut être un parasite ; trois de suite, la Click est partie. */
#define READ_FAILS_MAX  3
/* Une Click absente se cherche plus souvent qu'elle ne se lit : on vient sans doute de l'enfoncer. */
#define SEARCH_PERIOD_MS 5000

static struct {
    const oic_click_t *click;
    const oic_driver_t *driver;
    oic_on_value_t on_value;
    void *ctx;
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    TaskHandle_t task;
    SemaphoreHandle_t done;
    volatile oic_state_t state;
} s;

static bool rd16(void *ctx, uint8_t reg, uint16_t *value) {
    (void)ctx;
    uint8_t b[2];
    if (i2c_master_transmit_receive(s.dev, &reg, 1, b, sizeof b, I2C_TIMEOUT_MS) != ESP_OK) return false;
    *value = (uint16_t)(b[0] | b[1] << 8);
    return true;
}
static bool wr16(void *ctx, uint8_t reg, uint16_t value) {
    (void)ctx;
    uint8_t b[3] = { reg, (uint8_t)value, (uint8_t)(value >> 8) };
    return i2c_master_transmit(s.dev, b, sizeof b, I2C_TIMEOUT_MS) == ESP_OK;
}
static void wait_ms(void *ctx, uint32_t ms) { (void)ctx; vTaskDelay(pdMS_TO_TICKS(ms) + 1); }

static void lost(void) {
    if (s.state == OIC_STATE_RUNNING) {
        ESP_LOGW(TAG, "%s ne répond plus", s.click->name);
        for (size_t i = 0; i < s.click->entity_count; i++) s.on_value(&s.click->entities[i], NAN, s.ctx);
    }
    s.state = OIC_STATE_MISSING;
}

static void task(void *arg) {
    (void)arg;
    const oic_i2c_t bus = { rd16, wr16, wait_ms, NULL };
    float values[OIC_VALUES_MAX];
    int fails = 0;
    for (;;) {
        /* Une Click se reconnaît (registre d'identité) avant d'être lue : l'adresse seule ne dit pas qui répond. */
        if (s.state != OIC_STATE_RUNNING && s.driver->start(&bus)) {
            ESP_LOGI(TAG, "%s reconnue, lue toutes les %u s", s.click->name, s.click->period_s);
            s.state = OIC_STATE_RUNNING;
            fails = 0;
        }
        if (s.state == OIC_STATE_RUNNING) {
            if (s.driver->read(&bus, values)) {
                fails = 0;
                for (size_t i = 0; i < s.click->entity_count; i++) s.on_value(&s.click->entities[i], values[i], s.ctx);
            } else if (++fails >= READ_FAILS_MAX) {
                lost();
            }
        }
        uint32_t ms = s.state == OIC_STATE_RUNNING ? s.click->period_s * 1000u : SEARCH_PERIOD_MS;
        if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms))) break;   /* oic_stop */
    }
    if (s.state == OIC_STATE_RUNNING) s.driver->stop(&bus);
    xSemaphoreGive(s.done);
    vTaskDelete(NULL);
}

static void release(void) {
    if (s.dev) i2c_master_bus_rm_device(s.dev);
    if (s.bus) i2c_del_master_bus(s.bus);
    if (s.done) vSemaphoreDelete(s.done);
    memset(&s, 0, sizeof s);
}

void oic_stop(void) {
    if (!s.task) return;
    xTaskNotifyGive(s.task);
    xSemaphoreTake(s.done, portMAX_DELAY);
    release();
}

esp_err_t oic_start(const char *id, oic_on_value_t on_value, void *ctx) {
    const oic_click_t *click = oic_click_find(id);
    const oic_driver_t *driver = click ? oic_driver_find(click->compatible) : NULL;
    if (!driver || !click->i2c_address || click->entity_count > OIC_VALUES_MAX) return ESP_ERR_NOT_FOUND;
    oic_stop();
    s.click = click; s.driver = driver; s.on_value = on_value; s.ctx = ctx;
    s.state = OIC_STATE_MISSING;
    i2c_master_bus_config_t bus = {
        .i2c_port = -1, .sda_io_num = OIC_I2C_SDA, .scl_io_num = OIC_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,   /* en plus des rappels de la carte */
    };
    i2c_device_config_t dev = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = click->i2c_address, .scl_speed_hz = I2C_HZ };
    esp_err_t e = i2c_new_master_bus(&bus, &s.bus);
    if (e == ESP_OK) e = i2c_master_bus_add_device(s.bus, &dev, &s.dev);
    if (e == ESP_OK && !(s.done = xSemaphoreCreateBinary())) e = ESP_ERR_NO_MEM;
    if (e == ESP_OK && xTaskCreate(task, "click", TASK_STACK, NULL, TASK_PRIORITY, &s.task) != pdPASS) e = ESP_ERR_NO_MEM;
    if (e != ESP_OK) { ESP_LOGE(TAG, "%s : %s", click->name, esp_err_to_name(e)); s.task = NULL; release(); }
    return e;
}

oic_state_t oic_state(void) { return s.state; }

#endif

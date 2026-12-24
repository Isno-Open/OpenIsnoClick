/* Voir oic_wire.h. */
#include "oic_wire.h"

#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define SETTLE_MS 5   /* le multiplexeur bascule, ou la Click sort de sa remise à zéro */

/* Les durées du 1-Wire en microsecondes, vitesse normale (note d'application 126 de Maxim, et pilote officiel de MikroE). */
enum { RESET_LOW = 480, PRESENCE = 70, RESET_REST = 410, ONE_LOW = 6, ONE_REST = 64, ZERO_LOW = 60, ZERO_REST = 10, READ_LOW = 6, READ_SAMPLE = 9, READ_REST = 55 };

static int s_cs;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

/* Un créneau se joue à quelques microsecondes : sans interruption, un bit à la fois (70 µs au plus). */
static void slot(uint32_t low, uint32_t rest) {
    portENTER_CRITICAL(&s_mux);
    gpio_set_level(s_cs, 0);
    esp_rom_delay_us(low);
    gpio_set_level(s_cs, 1);
    portEXIT_CRITICAL(&s_mux);
    esp_rom_delay_us(rest);
}
static bool bit(void) {
    portENTER_CRITICAL(&s_mux);
    gpio_set_level(s_cs, 0);
    esp_rom_delay_us(READ_LOW);
    gpio_set_level(s_cs, 1);
    esp_rom_delay_us(READ_SAMPLE);
    const bool high = gpio_get_level(s_cs);
    portEXIT_CRITICAL(&s_mux);
    esp_rom_delay_us(READ_REST);
    return high;
}
static bool reset(void) {
    gpio_set_level(s_cs, 0);
    esp_rom_delay_us(RESET_LOW);   /* une interruption ne peut que l'allonger, ce qui est permis */
    portENTER_CRITICAL(&s_mux);
    gpio_set_level(s_cs, 1);
    esp_rom_delay_us(PRESENCE);
    const bool present = !gpio_get_level(s_cs);
    portEXIT_CRITICAL(&s_mux);
    esp_rom_delay_us(RESET_REST);
    return present && gpio_get_level(s_cs);   /* tenue à 0 par autre chose : ce n'est pas une réponse */
}
static void write_byte(uint8_t byte) {
    for (int i = 0; i < 8; i++) slot(byte >> i & 1 ? ONE_LOW : ZERO_LOW, byte >> i & 1 ? ONE_REST : ZERO_REST);
}
static uint8_t read_byte(void) {
    uint8_t byte = 0;
    for (int i = 0; i < 8; i++) byte |= (uint8_t)(bit() << i);
    return byte;
}
static void wait_ms(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms) + 1); }

/* gpio_config, et non gpio_reset_pin : celle-ci pose un rappel haut, qui suffirait à faire coller un relais. */
static void idle(int gpio, gpio_pullup_t up, gpio_pulldown_t down) {
    const gpio_config_t c = { .pin_bit_mask = 1ull << gpio, .mode = GPIO_MODE_INPUT, .pull_up_en = up, .pull_down_en = down };
    gpio_config(&c);
}

bool oic_wire_identify(int rst_gpio, int cs_gpio, oic_clickid_t *out) {
    static const oic_wire_t WIRE = { reset, write_byte, read_byte, wait_ms };
    if (rst_gpio < 0 || cs_gpio < 0) return false;
    s_cs = cs_gpio;
    idle(cs_gpio, GPIO_PULLUP_DISABLE, GPIO_PULLDOWN_ENABLE);
    idle(rst_gpio, GPIO_PULLUP_DISABLE, GPIO_PULLDOWN_DISABLE);
    gpio_set_level(rst_gpio, 0);
    gpio_set_direction(rst_gpio, GPIO_MODE_OUTPUT);
    wait_ms(SETTLE_MS);
    bool ok = false;
    if (gpio_get_level(cs_gpio)) {
        gpio_set_pull_mode(cs_gpio, GPIO_FLOATING);
        gpio_set_level(cs_gpio, 1);
        gpio_set_direction(cs_gpio, GPIO_MODE_INPUT_OUTPUT_OD);
        ok = oic_clickid_read(&WIRE, out);
        gpio_set_level(cs_gpio, 1);
    }
    idle(cs_gpio, GPIO_PULLUP_DISABLE, GPIO_PULLDOWN_DISABLE);
    idle(rst_gpio, GPIO_PULLUP_ENABLE, GPIO_PULLDOWN_DISABLE);
    wait_ms(SETTLE_MS);
    return ok;
}

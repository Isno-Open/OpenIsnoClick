/* La passerelle : les fonctions de mikroSDK 2, sur ce que le firmware prête (oic_host_t).
 * I2C, SPI, broches et PWM ; un pilote qui veut l'UART ou l'analogique échoue à l'édition de liens. */
#include "drv_digital_in.h"
#include "drv_digital_out.h"
#include "drv_i2c_master.h"
#include "drv_pwm.h"
#include "drv_spi_master.h"

static const oic_host_t *H;
static bool s_failed;
static spi_master_chip_select_polarity_t s_cs_polarity;

void mikrosdk_begin(const oic_host_t *host) { H = host; s_failed = false; }
bool mikrosdk_failed(void) { bool f = s_failed; s_failed = false; return f; }
static err_t result(bool ok) { if (!ok) s_failed = true; return ok ? 0 : -1; }

void mikrosdk_delay_us(uint32_t us) { H->delay_us(us); }

static bool wired(pin_name_t pin) { return pin >= 0 && pin < OIC_PIN_COUNT; }
static void drive(pin_name_t pin, bool level) { if (wired(pin)) H->pin_output((oic_pin_t)pin, level); }

err_t digital_out_init(digital_out_t *o, pin_name_t pin) { o->pin = pin; o->level = false; drive(pin, false); return 0; }
void digital_out_write(digital_out_t *o, uint8_t v) { o->level = v != 0; drive(o->pin, o->level); }
void digital_out_high(digital_out_t *o) { digital_out_write(o, 1); }
void digital_out_low(digital_out_t *o) { digital_out_write(o, 0); }
void digital_out_toggle(digital_out_t *o) { digital_out_write(o, !o->level); }

err_t digital_in_init(digital_in_t *i, pin_name_t pin) { i->pin = pin; if (wired(pin)) H->pin_input((oic_pin_t)pin); return 0; }
uint8_t digital_in_read(digital_in_t *i) { return wired(i->pin) && H->pin_read((oic_pin_t)i->pin); }

/* La vitesse du bus appartient au firmware : le bus est partagé. */
void i2c_master_configure_default(i2c_master_config_t *c) { memset(c, 0, sizeof *c); c->sda = c->scl = HAL_PIN_NC; }
err_t i2c_master_open(i2c_master_t *o, i2c_master_config_t *c) { o->config = *c; return I2C_MASTER_SUCCESS; }
err_t i2c_master_set_speed(i2c_master_t *o, uint32_t speed) { o->config.speed = speed; return I2C_MASTER_SUCCESS; }
err_t i2c_master_set_timeout(i2c_master_t *o, uint16_t n) { o->config.timeout_pass_count = n; return I2C_MASTER_SUCCESS; }
err_t i2c_master_set_slave_address(i2c_master_t *o, uint8_t a) { o->config.addr = a; return I2C_MASTER_SUCCESS; }
err_t i2c_master_write(i2c_master_t *o, uint8_t *d, size_t n) { return result(H->i2c(o->config.addr, d, n, NULL, 0)); }
err_t i2c_master_read(i2c_master_t *o, uint8_t *d, size_t n) { return result(H->i2c(o->config.addr, NULL, 0, d, n)); }
err_t i2c_master_write_then_read(i2c_master_t *o, uint8_t *t, size_t nt, uint8_t *r, size_t nr) { return result(H->i2c(o->config.addr, t, nt, r, nr)); }
void i2c_master_close(i2c_master_t *o) { (void)o; }

void spi_master_configure_default(spi_master_config_t *c) { memset(c, 0, sizeof *c); c->sck = c->miso = c->mosi = HAL_PIN_NC; c->speed = 100000; }
static err_t setup(spi_master_t *o) { return result(H->spi_setup(o->config.speed, o->config.mode)); }
err_t spi_master_open(spi_master_t *o, spi_master_config_t *c) { o->config = *c; return setup(o); }
err_t spi_master_set_speed(spi_master_t *o, uint32_t speed) { o->config.speed = speed; return setup(o); }
err_t spi_master_set_mode(spi_master_t *o, spi_master_mode_t mode) { o->config.mode = mode; return setup(o); }
err_t spi_master_set_default_write_data(spi_master_t *o, uint8_t v) { o->config.default_write_data = v; return 0; }
void spi_master_set_chip_select_polarity(spi_master_chip_select_polarity_t p) { s_cs_polarity = p; }
void spi_master_select_device(pin_name_t cs) { drive(cs, s_cs_polarity == SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_HIGH); }
void spi_master_deselect_device(pin_name_t cs) { drive(cs, s_cs_polarity == SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_LOW); }
err_t spi_master_write(spi_master_t *o, uint8_t *d, size_t n) { (void)o; return result(H->spi(d, NULL, n)); }
err_t spi_master_transfer(spi_master_t *o, uint8_t *t, uint8_t *r, size_t n) { (void)o; return result(H->spi(t, r, n)); }
err_t spi_master_read(spi_master_t *o, uint8_t *d, size_t n) { memset(d, o->config.default_write_data, n); return result(H->spi(d, d, n)); }
err_t spi_master_write_then_read(spi_master_t *o, uint8_t *t, size_t nt, uint8_t *r, size_t nr) {
    return spi_master_write(o, t, nt) == 0 ? spi_master_read(o, r, nr) : -1;
}
void spi_master_close(spi_master_t *o) { (void)o; }

/* Un PWM ne sort qu'après pwm_start. Un rapport hors de 0 à 1 est ramené dedans : c'est un ordre, pas une erreur. */
static err_t pwm_apply(pwm_t *o) {
    return result(wired(o->config.pin) && H->pwm((oic_pin_t)o->config.pin, o->running ? o->config.freq_hz : 0, o->running ? o->duty : 0));
}
void pwm_configure_default(pwm_config_t *c) { c->pin = HAL_PIN_NC; c->freq_hz = 5000; }
err_t pwm_open(pwm_t *o, pwm_config_t *c) { o->config = *c; o->duty = 0; o->running = false; return pwm_apply(o); }
err_t pwm_set_freq(pwm_t *o, uint32_t hz) { o->config.freq_hz = hz; return o->running ? pwm_apply(o) : PWM_SUCCESS; }
err_t pwm_set_duty(pwm_t *o, float d) { o->duty = d > 0 ? (d < 1 ? d : 1) : 0; return o->running ? pwm_apply(o) : PWM_SUCCESS; }
err_t pwm_start(pwm_t *o) { o->running = true; return pwm_apply(o); }
err_t pwm_stop(pwm_t *o) { o->running = false; return pwm_apply(o); }
void pwm_close(pwm_t *o) { pwm_stop(o); }

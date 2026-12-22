#pragma once
#include "preinit.h"
typedef enum { I2C_MASTER_SPEED_STANDARD, I2C_MASTER_SPEED_FULL, I2C_MASTER_SPEED_FAST, I2C_MASTER_SPEED_FASTPLUS } i2c_master_speed_t;
enum { I2C_MASTER_SUCCESS = 0, I2C_MASTER_ERROR = -1 };
typedef struct { uint8_t addr; pin_name_t sda, scl; uint32_t speed; uint16_t timeout_pass_count; } i2c_master_config_t;
typedef struct { i2c_master_config_t config; } i2c_master_t;
void i2c_master_configure_default(i2c_master_config_t *config);
err_t i2c_master_open(i2c_master_t *obj, i2c_master_config_t *config);
err_t i2c_master_set_speed(i2c_master_t *obj, uint32_t speed);
err_t i2c_master_set_timeout(i2c_master_t *obj, uint16_t count);
err_t i2c_master_set_slave_address(i2c_master_t *obj, uint8_t address);
err_t i2c_master_write(i2c_master_t *obj, uint8_t *data, size_t len);
err_t i2c_master_read(i2c_master_t *obj, uint8_t *data, size_t len);
err_t i2c_master_write_then_read(i2c_master_t *obj, uint8_t *tx, size_t tx_len, uint8_t *rx, size_t rx_len);
void i2c_master_close(i2c_master_t *obj);

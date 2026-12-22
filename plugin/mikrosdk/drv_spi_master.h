#pragma once
#include "preinit.h"
typedef enum { SPI_MASTER_MODE_0, SPI_MASTER_MODE_1, SPI_MASTER_MODE_2, SPI_MASTER_MODE_3 } spi_master_mode_t;
typedef enum { SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_LOW, SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_HIGH } spi_master_chip_select_polarity_t;
#define SPI_MASTER_MODE_DEFAULT SPI_MASTER_MODE_0
#define SPI_MASTER_CHIP_SELECT_DEFAULT_POLARITY SPI_MASTER_CHIP_SELECT_POLARITY_ACTIVE_LOW
enum { SPI_MASTER_SUCCESS = 0, SPI_MASTER_ERROR = -1 };
typedef struct { pin_name_t sck, miso, mosi; uint32_t speed; spi_master_mode_t mode; uint8_t default_write_data; } spi_master_config_t;
typedef struct { spi_master_config_t config; } spi_master_t;
void spi_master_configure_default(spi_master_config_t *config);
err_t spi_master_open(spi_master_t *obj, spi_master_config_t *config);
err_t spi_master_set_speed(spi_master_t *obj, uint32_t speed);
err_t spi_master_set_mode(spi_master_t *obj, spi_master_mode_t mode);
err_t spi_master_set_default_write_data(spi_master_t *obj, uint8_t value);
void spi_master_set_chip_select_polarity(spi_master_chip_select_polarity_t polarity);
void spi_master_select_device(pin_name_t cs);
void spi_master_deselect_device(pin_name_t cs);
err_t spi_master_write(spi_master_t *obj, uint8_t *data, size_t len);
err_t spi_master_read(spi_master_t *obj, uint8_t *data, size_t len);
err_t spi_master_write_then_read(spi_master_t *obj, uint8_t *tx, size_t tx_len, uint8_t *rx, size_t rx_len);
err_t spi_master_transfer(spi_master_t *obj, uint8_t *tx, uint8_t *rx, size_t len);
void spi_master_close(spi_master_t *obj);

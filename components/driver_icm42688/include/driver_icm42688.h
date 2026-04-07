#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "common_data_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    spi_host_device_t host;
    gpio_num_t sck_gpio;
    gpio_num_t miso_gpio;
    gpio_num_t mosi_gpio;
    gpio_num_t cs_gpio;
    int clock_hz;
} driver_icm42688_config_t;

esp_err_t driver_icm42688_init(const driver_icm42688_config_t *config);
esp_err_t driver_icm42688_read_raw(icm42688_raw_sample_t *out_sample);
esp_err_t driver_icm42688_convert_raw(const icm42688_raw_sample_t *raw_sample,
                                      icm42688_engineering_sample_t *out_sample);

#ifdef __cplusplus
}
#endif

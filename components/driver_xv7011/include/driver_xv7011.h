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
} driver_xv7011_config_t;

esp_err_t driver_xv7011_init(const driver_xv7011_config_t *config);
esp_err_t driver_xv7011_read_raw(xv7011_raw_sample_t *out_sample);
double driver_xv7011_raw_to_dps(int32_t raw_gyro_z);

#ifdef __cplusplus
}
#endif

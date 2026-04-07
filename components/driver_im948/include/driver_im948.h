#pragma once

#include "driver/gpio.h"
#include "esp_err.h"
#include "common_data_types.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t driver_im948_init(gpio_num_t tx_gpio, gpio_num_t rx_gpio);
esp_err_t driver_im948_update(void);
esp_err_t driver_im948_get_sample(im948_sample_t *out_sample);
esp_err_t driver_im948_request_device_status(void);
esp_err_t driver_im948_request_baudrate(void);
esp_err_t driver_im948_get_device_status(im948_device_status_t *out_status);

#ifdef __cplusplus
}
#endif

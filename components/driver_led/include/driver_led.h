#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t driver_led_init(gpio_num_t gpio_num, bool active_high);
esp_err_t driver_led_set(bool on);
esp_err_t driver_led_toggle(void);
esp_err_t driver_led_deinit(void);

#ifdef __cplusplus
}
#endif

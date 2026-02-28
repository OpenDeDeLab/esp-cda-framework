#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DRIVER_BUTTON_EVENT_SINGLE_CLICK = 0,
    DRIVER_BUTTON_EVENT_DOUBLE_CLICK,
    DRIVER_BUTTON_EVENT_LONG_PRESS,
} driver_button_event_t;

typedef void (*driver_button_event_cb_t)(driver_button_event_t event, void *user_ctx);

esp_err_t driver_button_init(gpio_num_t gpio_num, uint8_t active_level, driver_button_event_cb_t cb, void *user_ctx);
esp_err_t driver_button_deinit(void);

#ifdef __cplusplus
}
#endif

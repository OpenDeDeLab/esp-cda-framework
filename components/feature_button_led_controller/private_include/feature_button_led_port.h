#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t feature_button_led_port_set_led(bool on);
esp_err_t feature_button_led_port_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms);

#ifdef __cplusplus
}
#endif

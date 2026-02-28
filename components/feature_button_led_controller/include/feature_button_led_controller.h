#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "common_data_types.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t feature_button_led_controller_init(void);
esp_err_t feature_button_led_controller_handle_command(app_command_t command, uint32_t now_ms);
esp_err_t feature_button_led_controller_tick(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

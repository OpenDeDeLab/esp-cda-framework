#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t feedback_hal_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms);

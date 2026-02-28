#include "feedback_hal.h"
#include "hal_interface.h"

esp_err_t feedback_hal_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms)
{
    return hal_buzzer_beep(count, duration_ms, interval_ms);
}

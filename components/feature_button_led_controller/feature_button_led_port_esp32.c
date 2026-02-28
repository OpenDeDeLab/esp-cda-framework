#include "feature_button_led_port.h"
#include "hal_interface.h"

esp_err_t feature_button_led_port_set_led(bool on)
{
    return hal_led_set(on);
}

esp_err_t feature_button_led_port_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms)
{
    return hal_buzzer_beep(count, duration_ms, interval_ms);
}

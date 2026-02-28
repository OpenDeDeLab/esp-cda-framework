#include "feature_button_led_controller.h"

#include <stdbool.h>
#include <stdint.h>
#include "feature_button_led_port.h"

typedef enum {
    CONTROLLER_MODE_IDLE = 0,
    CONTROLLER_MODE_STEADY_ON,
    CONTROLLER_MODE_HEARTBEAT,
    CONTROLLER_MODE_PANIC,
} controller_mode_t;

typedef struct {
    bool initialized;
    bool led_on;
    controller_mode_t mode;
    uint32_t last_transition_ms;
    uint32_t panic_deadline_ms;
} controller_state_t;

static controller_state_t s_state = { 0 };

static const uint32_t HEARTBEAT_OFF_DELAY_MS = 250;
static const uint32_t HEARTBEAT_ON_DELAY_MS = 1000;
static const uint32_t PANIC_TOGGLE_INTERVAL_MS = 150;
static const uint32_t PANIC_DURATION_MS = 5000;

static bool elapsed(uint32_t now_ms, uint32_t start_ms, uint32_t delay_ms)
{
    return (uint32_t)(now_ms - start_ms) >= delay_ms;
}

static bool reached(uint32_t now_ms, uint32_t deadline_ms)
{
    return (int32_t)(now_ms - deadline_ms) >= 0;
}

static esp_err_t set_led(bool on)
{
    esp_err_t err = feature_button_led_port_set_led(on);
    if (err != ESP_OK) {
        return err;
    }
    s_state.led_on = on;
    return ESP_OK;
}

esp_err_t feature_button_led_controller_init(void)
{
    s_state.initialized = true;
    s_state.mode = CONTROLLER_MODE_IDLE;
    s_state.last_transition_ms = 0;
    s_state.panic_deadline_ms = 0;
    return set_led(false);
}

esp_err_t feature_button_led_controller_handle_command(app_command_t command, uint32_t now_ms)
{
    if (!s_state.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    switch (command) {
        case CMD_BUTTON_SINGLE_CLICK:
            s_state.mode = CONTROLLER_MODE_STEADY_ON;
            s_state.last_transition_ms = now_ms;
            s_state.panic_deadline_ms = 0;
            {
                esp_err_t err = set_led(true);
                if (err != ESP_OK) {
                    return err;
                }
            }
            return feature_button_led_port_beep(1, 80, 20);

        case CMD_BUTTON_DOUBLE_CLICK:
            s_state.mode = CONTROLLER_MODE_HEARTBEAT;
            s_state.last_transition_ms = now_ms;
            s_state.panic_deadline_ms = 0;
            return set_led(true);

        case CMD_BUTTON_LONG_PRESS:
            s_state.mode = CONTROLLER_MODE_PANIC;
            s_state.last_transition_ms = now_ms;
            s_state.panic_deadline_ms = now_ms + PANIC_DURATION_MS;
            {
                esp_err_t err = set_led(true);
                if (err != ESP_OK) {
                    return err;
                }
            }
            return feature_button_led_port_beep(3, 120, 80);

        default:
            return ESP_ERR_INVALID_ARG;
    }
}

esp_err_t feature_button_led_controller_tick(uint32_t now_ms)
{
    if (!s_state.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    switch (s_state.mode) {
        case CONTROLLER_MODE_HEARTBEAT: {
            uint32_t delay_ms = s_state.led_on ? HEARTBEAT_OFF_DELAY_MS : HEARTBEAT_ON_DELAY_MS;
            if (elapsed(now_ms, s_state.last_transition_ms, delay_ms)) {
                s_state.last_transition_ms = now_ms;
                return set_led(!s_state.led_on);
            }
            return ESP_OK;
        }

        case CONTROLLER_MODE_PANIC:
            if (reached(now_ms, s_state.panic_deadline_ms)) {
                s_state.mode = CONTROLLER_MODE_STEADY_ON;
                s_state.last_transition_ms = now_ms;
                return set_led(true);
            }
            if (elapsed(now_ms, s_state.last_transition_ms, PANIC_TOGGLE_INTERVAL_MS)) {
                s_state.last_transition_ms = now_ms;
                return set_led(!s_state.led_on);
            }
            return ESP_OK;

        case CONTROLLER_MODE_IDLE:
        case CONTROLLER_MODE_STEADY_ON:
        default:
            return ESP_OK;
    }
}

#include "hal_interface.h"
#include "driver_buzzer.h"
#include "driver_button.h"
#include "driver_led.h"
#include "esp_log.h"

static const char *TAG = "HAL_ESP32";

#define HAL_BUZZER_GPIO         ((gpio_num_t)CONFIG_HAL_ESP32_BUZZER_GPIO)
#define HAL_BUZZER_FREQ_HZ      (CONFIG_HAL_ESP32_BUZZER_FREQ_HZ)
#define HAL_LED_GPIO            ((gpio_num_t)CONFIG_HAL_ESP32_LED_GPIO)
#define HAL_LED_ACTIVE_HIGH     (CONFIG_HAL_ESP32_LED_ACTIVE_HIGH)
#define HAL_BUTTON_GPIO         ((gpio_num_t)CONFIG_HAL_ESP32_BUTTON_GPIO)
#define HAL_BUTTON_ACTIVE_LEVEL (CONFIG_HAL_ESP32_BUTTON_ACTIVE_LEVEL)

static hal_button_event_cb_t s_button_cb = NULL;
static void *s_button_user_ctx = NULL;

static void button_event_adapter(driver_button_event_t event, void *user_ctx)
{
    (void)user_ctx;
    if (s_button_cb == NULL) {
        return;
    }

    hal_button_event_t hal_event = HAL_BUTTON_EVENT_SINGLE_CLICK;
    switch (event) {
        case DRIVER_BUTTON_EVENT_SINGLE_CLICK:
            hal_event = HAL_BUTTON_EVENT_SINGLE_CLICK;
            break;
        case DRIVER_BUTTON_EVENT_DOUBLE_CLICK:
            hal_event = HAL_BUTTON_EVENT_DOUBLE_CLICK;
            break;
        case DRIVER_BUTTON_EVENT_LONG_PRESS:
            hal_event = HAL_BUTTON_EVENT_LONG_PRESS;
            break;
        default:
            return;
    }

    s_button_cb(hal_event, s_button_user_ctx);
}

/*==============================================================================
 * 蜂鸣器 HAL 实现（示例）
 *============================================================================*/
esp_err_t hal_buzzer_init(void) {
    ESP_LOGI(TAG, "Init buzzer on GPIO %d", HAL_BUZZER_GPIO);
    return driver_buzzer_init(HAL_BUZZER_GPIO, HAL_BUZZER_FREQ_HZ);
}

esp_err_t hal_buzzer_beep(uint8_t count, uint32_t duration_ms, uint32_t interval_ms) {
    return driver_buzzer_beep(count, duration_ms, interval_ms);
}

esp_err_t hal_led_init(void)
{
    ESP_LOGI(TAG, "Init LED on GPIO %d", HAL_LED_GPIO);
    return driver_led_init(HAL_LED_GPIO, HAL_LED_ACTIVE_HIGH);
}

esp_err_t hal_led_set(bool on)
{
    return driver_led_set(on);
}

esp_err_t hal_led_toggle(void)
{
    return driver_led_toggle();
}

esp_err_t hal_button_init(hal_button_event_cb_t cb, void *user_ctx)
{
    if (cb == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    s_button_cb = cb;
    s_button_user_ctx = user_ctx;
    ESP_LOGI(TAG, "Init button on GPIO %d", HAL_BUTTON_GPIO);
    return driver_button_init(HAL_BUTTON_GPIO, HAL_BUTTON_ACTIVE_LEVEL, button_event_adapter, NULL);
}

esp_err_t hal_button_deinit(void)
{
    s_button_cb = NULL;
    s_button_user_ctx = NULL;
    return driver_button_deinit();
}

/*==============================================================================
 * 用户自定义 HAL 实现从这里开始
 *============================================================================*/

#include "driver_led.h"
#include "esp_log.h"

static const char *TAG = "DRIVER_LED";

static bool s_initialized = false;
static gpio_num_t s_led_gpio = -1;
static bool s_active_high = true;
static bool s_led_on = false;

static void apply_level(bool on)
{
    int level = on ? (s_active_high ? 1 : 0) : (s_active_high ? 0 : 1);
    gpio_set_level(s_led_gpio, level);
    s_led_on = on;
}

esp_err_t driver_led_init(gpio_num_t gpio_num, bool active_high)
{
    if (s_initialized) {
        return ESP_OK;
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << gpio_num),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));

    s_led_gpio = gpio_num;
    s_active_high = active_high;
    apply_level(false);
    s_initialized = true;

    ESP_LOGI(TAG, "LED initialized on GPIO %d (active_high=%d)", gpio_num, active_high);
    return ESP_OK;
}

esp_err_t driver_led_set(bool on)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    apply_level(on);
    return ESP_OK;
}

esp_err_t driver_led_toggle(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    apply_level(!s_led_on);
    return ESP_OK;
}

esp_err_t driver_led_deinit(void)
{
    if (!s_initialized) {
        return ESP_OK;
    }

    gpio_reset_pin(s_led_gpio);
    s_initialized = false;
    s_led_gpio = -1;
    s_led_on = false;
    return ESP_OK;
}

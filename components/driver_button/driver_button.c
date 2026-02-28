#include "driver_button.h"

#include "iot_button.h"
#include "esp_log.h"

static const char *TAG = "DRIVER_BUTTON";

static button_handle_t s_button = NULL;
static driver_button_event_cb_t s_event_cb = NULL;
static void *s_user_ctx = NULL;

static void emit_event(driver_button_event_t event)
{
    if (s_event_cb != NULL) {
        s_event_cb(event, s_user_ctx);
    }
}

static void on_single_click(void *button_handle, void *usr_data)
{
    (void)button_handle;
    (void)usr_data;
    emit_event(DRIVER_BUTTON_EVENT_SINGLE_CLICK);
}

static void on_double_click(void *button_handle, void *usr_data)
{
    (void)button_handle;
    (void)usr_data;
    emit_event(DRIVER_BUTTON_EVENT_DOUBLE_CLICK);
}

static void on_long_press_start(void *button_handle, void *usr_data)
{
    (void)button_handle;
    (void)usr_data;
    emit_event(DRIVER_BUTTON_EVENT_LONG_PRESS);
}

esp_err_t driver_button_init(gpio_num_t gpio_num, uint8_t active_level, driver_button_event_cb_t cb, void *user_ctx)
{
    if (s_button != NULL) {
        s_event_cb = cb;
        s_user_ctx = user_ctx;
        return ESP_OK;
    }

    button_config_t cfg = {
        .type = BUTTON_TYPE_GPIO,
        .gpio_button_config = {
            .gpio_num = gpio_num,
            .active_level = active_level,
        },
    };

    s_button = iot_button_create(&cfg);
    if (s_button == NULL) {
        ESP_LOGE(TAG, "Failed to create button on GPIO %d", gpio_num);
        return ESP_FAIL;
    }

    s_event_cb = cb;
    s_user_ctx = user_ctx;

    esp_err_t err = ESP_OK;
    err |= iot_button_register_cb(s_button, BUTTON_SINGLE_CLICK, on_single_click, NULL);
    err |= iot_button_register_cb(s_button, BUTTON_DOUBLE_CLICK, on_double_click, NULL);
    err |= iot_button_register_cb(s_button, BUTTON_LONG_PRESS_START, on_long_press_start, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register button callbacks");
        iot_button_delete(s_button);
        s_button = NULL;
        s_event_cb = NULL;
        s_user_ctx = NULL;
        return err;
    }

    ESP_LOGI(TAG, "Button initialized on GPIO %d (active_level=%d)", gpio_num, active_level);
    return ESP_OK;
}

esp_err_t driver_button_deinit(void)
{
    if (s_button == NULL) {
        return ESP_OK;
    }

    esp_err_t err = iot_button_delete(s_button);
    s_button = NULL;
    s_event_cb = NULL;
    s_user_ctx = NULL;
    return err;
}

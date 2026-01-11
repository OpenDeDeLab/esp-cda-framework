// components/feature_feedback_manager/feature_feedback_manager.c
// ESP-IDF CDA Template - Feedback Manager (Example Feature)

#include "feature_feedback_manager.h"
#include "hal_interface.h"
#include "esp_log.h"

static const char *TAG = "FEEDBACK_MGR";

esp_err_t feature_feedback_manager_init(void) {
    ESP_LOGI(TAG, "Feedback manager initialized");
    return ESP_OK;
}

esp_err_t feature_feedback_show(feedback_type_t type) {
    switch (type) {
        case FEEDBACK_SUCCESS:
            hal_buzzer_beep(1, 100, 0);
            break;
        case FEEDBACK_ERROR:
            hal_buzzer_beep(3, 100, 100);
            break;
        case FEEDBACK_WARNING:
            hal_buzzer_beep(2, 100, 100);
            break;
        // 用户自定义反馈处理从这里开始
        // case FEEDBACK_YOUR_TYPE:
        //     break;
        default:
            return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

esp_err_t feature_feedback_stop(void) {
    return ESP_OK;
}

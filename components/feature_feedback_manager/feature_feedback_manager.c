// components/feature_feedback_manager/feature_feedback_manager.c
// ESP-IDF CDA Template - Feedback Manager (Example Feature)

#include "feature_feedback_manager.h"
#include "feedback_policy.h"
#include "esp_log.h"

static const char *TAG = "FEEDBACK_MGR";

esp_err_t feature_feedback_manager_init(void) {
    ESP_LOGI(TAG, "Feedback manager initialized");
    return ESP_OK;
}

esp_err_t feature_feedback_show(feedback_type_t type) {
    switch (type) {
        case FEEDBACK_SUCCESS:
            return feedback_policy_show(FEEDBACK_POLICY_SUCCESS);
        case FEEDBACK_ERROR:
            return feedback_policy_show(FEEDBACK_POLICY_ERROR);
        case FEEDBACK_WARNING:
            return feedback_policy_show(FEEDBACK_POLICY_WARNING);
        // 用户自定义反馈处理从这里开始
        // case FEEDBACK_YOUR_TYPE:
        //     break;
        default:
            return ESP_ERR_INVALID_ARG;
    }

    return ESP_ERR_INVALID_ARG;
}

esp_err_t feature_feedback_stop(void) {
    return ESP_OK;
}

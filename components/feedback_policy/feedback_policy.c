#include "feedback_policy.h"
#include "feedback_hal.h"

esp_err_t feedback_policy_show(feedback_policy_type_t type)
{
    switch (type) {
        case FEEDBACK_POLICY_SUCCESS:
            return feedback_hal_buzzer_beep(1, 100, 0);
        case FEEDBACK_POLICY_ERROR:
            return feedback_hal_buzzer_beep(3, 100, 100);
        case FEEDBACK_POLICY_WARNING:
            return feedback_hal_buzzer_beep(2, 100, 100);
        default:
            return ESP_ERR_INVALID_ARG;
    }
}

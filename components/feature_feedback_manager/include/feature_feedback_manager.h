#ifndef FEATURE_FEEDBACK_MANAGER_H
#define FEATURE_FEEDBACK_MANAGER_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FEEDBACK_SUCCESS,
    FEEDBACK_ERROR,
    FEEDBACK_WARNING,
    // 用户自定义反馈类型从这里开始
    // FEEDBACK_YOUR_TYPE,
} feedback_type_t;

esp_err_t feature_feedback_manager_init(void);
esp_err_t feature_feedback_show(feedback_type_t type);
esp_err_t feature_feedback_stop(void);

#ifdef __cplusplus
}
#endif

#endif

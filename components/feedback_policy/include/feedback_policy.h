#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FEEDBACK_POLICY_SUCCESS = 0,
    FEEDBACK_POLICY_ERROR,
    FEEDBACK_POLICY_WARNING,
} feedback_policy_type_t;

esp_err_t feedback_policy_show(feedback_policy_type_t type);

#ifdef __cplusplus
}
#endif

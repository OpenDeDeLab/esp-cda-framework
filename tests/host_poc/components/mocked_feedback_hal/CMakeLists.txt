idf_component_get_property(feedback_policy_dir feedback_policy COMPONENT_DIR)

idf_component_mock(
    INCLUDE_DIRS "${feedback_policy_dir}/private_include"
    REQUIRES freertos
    MOCK_HEADER_FILES "${feedback_policy_dir}/private_include/feedback_hal.h"
)

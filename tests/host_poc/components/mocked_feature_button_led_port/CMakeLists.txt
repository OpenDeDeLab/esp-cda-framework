idf_component_get_property(controller_dir feature_button_led_controller COMPONENT_DIR)

idf_component_mock(
    INCLUDE_DIRS "${controller_dir}/private_include"
    REQUIRES freertos
    MOCK_HEADER_FILES "${controller_dir}/private_include/feature_button_led_port.h"
)

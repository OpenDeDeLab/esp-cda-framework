idf_component_register(SRCS "test_app_main.c"
                       INCLUDE_DIRS "."
                       REQUIRES unity
                                feedback_policy
                                mocked_feedback_hal
                                feature_button_led_controller
                                mocked_feature_button_led_port)

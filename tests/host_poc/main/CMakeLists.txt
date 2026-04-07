idf_component_register(SRCS "test_app_main.c"
                       INCLUDE_DIRS "."
                       REQUIRES unity
                                feedback_policy
                                mocked_feedback_hal
                                hal_mock
                                service_icm_im948_benchmark
                                service_icm42688_vqf
                                service_sensor_sampler
                                feature_button_led_controller
                                mocked_feature_button_led_port)

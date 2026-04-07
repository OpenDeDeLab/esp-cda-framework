# components/app_coordinator/CMakeLists.txt
idf_component_register(SRCS "app_coordinator.c"
                       INCLUDE_DIRS "include"
                       REQUIRES common_data_types
                                hal_interface
                                service_icm_im948_benchmark
                                service_icm42688_vqf
                                service_sensor_sampler
                                feature_feedback_manager
                                feature_button_led_controller
                                esp_timer
                                freertos)

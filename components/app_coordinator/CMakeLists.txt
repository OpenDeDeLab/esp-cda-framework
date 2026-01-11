# components/app_coordinator/CMakeLists.txt
idf_component_register(SRCS "app_coordinator.c"
                       INCLUDE_DIRS "include"
                       REQUIRES common_data_types
                                hal_interface
                                feature_feedback_manager
                                esp_timer
                                freertos)

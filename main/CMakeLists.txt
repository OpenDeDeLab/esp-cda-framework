# main/CMakeLists.txt
idf_component_register(SRCS "app_main.c"
                       INCLUDE_DIRS "."
                       REQUIRES
                               common_data_types
                               app_coordinator
                               hal_esp32
                               nvs_flash
                               freertos
                               log)

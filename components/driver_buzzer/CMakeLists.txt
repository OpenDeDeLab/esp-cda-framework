# components/driver_buzzer/CMakeLists.txt
idf_component_register(SRCS "driver_buzzer.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_ledc
                                esp_driver_gpio
                                log
                                freertos)
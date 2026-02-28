idf_component_register(
    SRCS "driver_button.c"
    INCLUDE_DIRS "include"
    REQUIRES espressif__button
             esp_driver_gpio
             log
)

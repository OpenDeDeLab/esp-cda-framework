idf_component_register(
    SRCS "driver_im948.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_uart freertos log common_data_types esp_timer
)

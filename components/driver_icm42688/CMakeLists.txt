idf_component_register(
    SRCS "driver_icm42688.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_spi esp_timer log common_data_types freertos
)

set(srcs "feature_button_led_controller.c")
set(priv_requires "")

if(NOT IDF_TARGET STREQUAL "linux")
    list(APPEND srcs "feature_button_led_port_esp32.c")
    list(APPEND priv_requires hal_interface)
endif()

if(priv_requires)
    idf_component_register(
        SRCS ${srcs}
        INCLUDE_DIRS "include"
        PRIV_INCLUDE_DIRS "private_include"
        REQUIRES common_data_types
        PRIV_REQUIRES ${priv_requires}
    )
else()
    idf_component_register(
        SRCS ${srcs}
        INCLUDE_DIRS "include"
        PRIV_INCLUDE_DIRS "private_include"
        REQUIRES common_data_types
    )
endif()

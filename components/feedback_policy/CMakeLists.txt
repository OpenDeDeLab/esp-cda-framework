set(srcs "feedback_policy.c")
set(priv_requires "")

if(NOT IDF_TARGET STREQUAL "linux")
    list(APPEND srcs "feedback_hal_esp32_port.c")
    list(APPEND priv_requires hal_interface)
endif()

if(priv_requires)
    idf_component_register(
        SRCS ${srcs}
        INCLUDE_DIRS "include"
        PRIV_INCLUDE_DIRS "private_include"
        PRIV_REQUIRES ${priv_requires}
    )
else()
    idf_component_register(
        SRCS ${srcs}
        INCLUDE_DIRS "include"
        PRIV_INCLUDE_DIRS "private_include"
    )
endif()

cmake_minimum_required(VERSION 3.16)

set(COMPONENTS main)
list(APPEND EXTRA_COMPONENT_DIRS
     "${CMAKE_CURRENT_LIST_DIR}/../../components/feedback_policy")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(host_poc)

cmake_minimum_required(VERSION 3.20)

project(static-one-way-polled LANGUAGES C)

add_executable(static-temp-sensor
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApxNode_TempSensor.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/sensor_main.c
)

target_include_directories(static-temp-sensor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(static-temp-sensor PRIVATE
    apx_core
    Threads::Threads
)

add_executable(static-temp-display
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApxNode_TempDisplay.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/display_main.c
)

target_include_directories(static-temp-display PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(static-temp-display PRIVATE
    apx_core
    Threads::Threads
)

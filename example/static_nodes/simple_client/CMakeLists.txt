cmake_minimum_required(VERSION 3.20)

project(static-simple-client LANGUAGES C)

add_executable(static-simple-client
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApxNode_SimpleClient.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c
)

target_include_directories(static-simple-client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(static-simple-client PRIVATE
    apx_core
    Threads::Threads
)

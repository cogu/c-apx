cmake_minimum_required(VERSION 3.20)

project(simple-client LANGUAGES C)

add_executable(simple-client
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c
)

target_link_libraries(simple-client PRIVATE
    apx_core
    Threads::Threads
)

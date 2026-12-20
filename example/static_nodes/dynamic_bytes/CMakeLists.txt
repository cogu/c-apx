cmake_minimum_required(VERSION 3.20)

project(static-dyn-bytes LANGUAGES C)

add_executable(static-dyn-bytes
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApxNode_DynBytes.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c
)

target_include_directories(static-dyn-bytes PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(static-dyn-bytes PRIVATE
    apx_core
    Threads::Threads
)

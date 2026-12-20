cmake_minimum_required(VERSION 3.20)

project(static-reference-nodes LANGUAGES C)

add_executable(static-ref-provider
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApxNode_RefProvider.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/provider_main.c
)

target_include_directories(static-ref-provider PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(static-ref-provider PRIVATE
    apx_core
    Threads::Threads
)

add_executable(static-ref-consumer
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApxNode_RefConsumer.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/consumer_main.c
)

target_include_directories(static-ref-consumer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(static-ref-consumer PRIVATE
    apx_core
    Threads::Threads
)

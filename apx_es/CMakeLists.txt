# Embedded APX-ES static library (zero-heap, zero-OS, strict C99)
# Can be built either via the root c-apx CMakeLists.txt (APX_BUILD_ES=ON) or
# standalone for bare-metal cross-compilation (e.g. cmake -S apx_es ...).

cmake_minimum_required(VERSION 3.28)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(apx_es LANGUAGES C)
    set(APX_ES_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
else()
    set(APX_ES_REPO_ROOT "${CMAKE_SOURCE_DIR}")
endif()

set(APX_ES_HEADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/cfg.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/platform.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/transport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/rmf_codec.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/file.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/file_map.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/file_manager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/node.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/apx_es/client.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/facade/apx/static_node.h
)

set(APX_ES_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/rmf_codec.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/file.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/file_map.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/file_manager.c
)

set(APX_ES_CLIENT_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/node.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/client.c
)

set(APX_ES_SHARED_ZERO_HEAP_SOURCES
    ${APX_ES_REPO_ROOT}/apx_core/src/numheader.c
    ${APX_ES_REPO_ROOT}/cutil/src/pack.c
    ${APX_ES_REPO_ROOT}/adt/src/adt_utf8.c
    ${APX_ES_REPO_ROOT}/adt/src/adt_ringbuf.c
    ${APX_ES_REPO_ROOT}/adt/src/adt_byte_ringbuf.c
    ${APX_ES_REPO_ROOT}/bstr/src/bstr.c
)

# Standalone zero-heap embedded library (apx::apx_es)
add_library(apx_es STATIC
    ${APX_ES_HEADERS}
    ${APX_ES_CORE_SOURCES}
    ${APX_ES_CLIENT_SOURCES}
    ${APX_ES_SHARED_ZERO_HEAP_SOURCES}
)
add_library(apx::apx_es ALIAS apx_es)
target_compile_features(apx_es PUBLIC c_std_99)
target_compile_definitions(apx_es PUBLIC
    ADT_NO_HEAP_MEM=1
    BSTR_NO_HEAP=1
)
if(DEFINED BYTE_ORDER_VALUE)
    target_compile_definitions(apx_es PRIVATE PLATFORM_BYTE_ORDER=${BYTE_ORDER_VALUE})
endif()
target_include_directories(apx_es PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/facade>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${APX_ES_REPO_ROOT}/apx_core/include>
    $<BUILD_INTERFACE:${APX_ES_REPO_ROOT}/adt/include>
    $<BUILD_INTERFACE:${APX_ES_REPO_ROOT}/bstr/include>
    $<BUILD_INTERFACE:${APX_ES_REPO_ROOT}/cutil/include>
)

if(UNIT_TEST)
    # Thin core-only archive for wire-parity tests that also link apx_core
    add_library(apx_es_core_only STATIC
        ${APX_ES_HEADERS}
        ${APX_ES_CORE_SOURCES}
    )
    target_compile_features(apx_es_core_only PUBLIC c_std_99)
    target_include_directories(apx_es_core_only PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/apx_core/include
        ${CMAKE_SOURCE_DIR}/adt/include
        ${CMAKE_SOURCE_DIR}/bstr/include
        ${CMAKE_SOURCE_DIR}/cutil/include
    )

    # Pure APX-ES unit tests linked ONLY against standalone zero-heap libapx_es.a
    # Compiles unmodified golden static nodes from example/static_nodes/.
    add_executable(apx_es_unit
        test/test_main.c
        test/mock_transport.c
        test/testsuite_es_rmf_codec.c
        test/testsuite_es_file_map.c
        test/testsuite_es_file_manager.c
        test/testsuite_es_node.c
        test/testsuite_es_client.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/simple_client/src/ApxNode_SimpleClient.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/one_way_polled/src/ApxNode_TempSensor.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/one_way_polled/src/ApxNode_TempDisplay.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/src/ApxNode_RefProvider.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/src/ApxNode_RefConsumer.c
    )
    target_link_libraries(apx_es_unit PRIVATE apx_es cutest)
    target_include_directories(apx_es_unit PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/test
        ${CMAKE_SOURCE_DIR}/example/static_nodes/simple_client/include
        ${CMAKE_SOURCE_DIR}/example/static_nodes/one_way_polled/include
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/include
    )
    target_compile_definitions(apx_es_unit PRIVATE UNIT_TEST)

    add_test(NAME apx_es_unit_test COMMAND apx_es_unit)
    set_tests_properties(apx_es_unit_test PROPERTIES
        PASS_REGULAR_EXPRESSION "OK \\([0-9]+ tests\\)"
        LABELS "unit;apx_es"
    )

    # Wire-parity tests comparing apx_es rmf_codec against apx_core remotefile.c
    add_executable(apx_es_parity_unit
        test/test_parity_main.c
        test/testsuite_es_rmf_parity.c
    )
    target_link_libraries(apx_es_parity_unit PRIVATE apx_es_core_only apx_core cutest)
    target_include_directories(apx_es_parity_unit PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/test
    )
    target_compile_definitions(apx_es_parity_unit PRIVATE UNIT_TEST)

    add_test(NAME apx_es_parity_test COMMAND apx_es_parity_unit)
    set_tests_properties(apx_es_parity_test PROPERTIES
        PASS_REGULAR_EXPRESSION "OK \\([0-9]+ tests\\)"
        LABELS "unit;apx_es"
    )

    # Automated zero-heap & zero-OS symbol gate on libapx_es.a
    if(UNIX AND NOT APPLE)
        find_program(APX_NM_EXECUTABLE NAMES nm llvm-nm)
        if(APX_NM_EXECUTABLE)
            add_test(
                NAME apx_es_zero_heap_check
                COMMAND ${CMAKE_COMMAND}
                    -DNM_EXECUTABLE=${APX_NM_EXECUTABLE}
                    -DTARGET_FILE=$<TARGET_FILE:apx_es>
                    -P ${CMAKE_SOURCE_DIR}/cmake/check_zero_heap.cmake
            )
            set_tests_properties(apx_es_zero_heap_check PROPERTIES
                LABELS "unit;apx_es"
            )
        endif()
    endif()
endif()

# POSIX host simulation port & live interop test runners (never compiled into libapx_es.a)
if(UNIX AND NOT UNIT_TEST AND APX_BUILD_EXAMPLES AND TARGET msocket)
    add_library(apx_es_host_posix STATIC
        port/host_posix/apx_es_host_platform.h
        port/host_posix/apx_es_host_platform.c
        port/host_posix/apx_es_host_transport.h
        port/host_posix/apx_es_host_transport.c
    )
    target_link_libraries(apx_es_host_posix PUBLIC apx_es msocket Threads::Threads)
    target_include_directories(apx_es_host_posix PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/port/host_posix
    )

    add_executable(apx-es-simple-client
        port/host_posix/apps/es_simple_client_main.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/simple_client/src/ApxNode_SimpleClient.c
    )
    target_link_libraries(apx-es-simple-client PRIVATE apx_es_host_posix)
    target_include_directories(apx-es-simple-client PRIVATE
        ${CMAKE_SOURCE_DIR}/example/static_nodes/simple_client/include
    )

    add_executable(apx-es-ref-provider
        port/host_posix/apps/es_ref_provider_main.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/src/ApxNode_RefProvider.c
    )
    target_link_libraries(apx-es-ref-provider PRIVATE apx_es_host_posix)
    target_include_directories(apx-es-ref-provider PRIVATE
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/include
    )

    add_executable(apx-es-ref-consumer
        port/host_posix/apps/es_ref_consumer_main.c
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/src/ApxNode_RefConsumer.c
    )
    target_link_libraries(apx-es-ref-consumer PRIVATE apx_es_host_posix)
    target_include_directories(apx-es-ref-consumer PRIVATE
        ${CMAKE_SOURCE_DIR}/example/static_nodes/reference_nodes/include
    )
endif()

cmake_minimum_required(VERSION 3.28)


project(apx_core LANGUAGES C VERSION 0.5.0)
set(APX_VERSION_SUFFIX "")
set(APX_VERSION_FULL "${PROJECT_VERSION}${APX_VERSION_SUFFIX}")

if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_DISABLE_IN_SOURCE_BUILD ON)
    set(CMAKE_DISABLE_SOURCE_CHANGES ON)
    set(CMAKE_C_STANDARD 99)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    set(CMAKE_OPTIMIZE_DEPENDENCIES ON)
endif()

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/W4)
    option(ENABLE_MSVC_ANALYZE "Enable MSVC static code analysis (/analyze)" OFF)
    if(ENABLE_MSVC_ANALYZE)
        add_compile_options(/analyze)
    endif()
else()
    add_compile_options(-Wall -Wextra -Wno-unused-function)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Choose the type of build." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

option(UNIT_TEST "Unit Test Build" OFF)
option(LEAK_CHECK "Memory Leak Detection" OFF)
option(APX_ENABLE_CLANG_TIDY "Enable clang-tidy static analysis" OFF)
include(GNUInstallDirs)
include(cmake/ApxExtension.cmake)

if(APX_ENABLE_CLANG_TIDY AND NOT CMAKE_C_CLANG_TIDY)
    set(_apx_tidy_candidates)
    if(APX_CLANG_VERSION)
        list(APPEND _apx_tidy_candidates "clang-tidy-${APX_CLANG_VERSION}")
    else()
        if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_C_COMPILER_VERSION MATCHES "^([0-9]+)")
            list(APPEND _apx_tidy_candidates "clang-tidy-${CMAKE_MATCH_1}")
        endif()
        list(APPEND _apx_tidy_candidates clang-tidy-22 clang-tidy-21 clang-tidy)
        list(REMOVE_DUPLICATES _apx_tidy_candidates)
    endif()

    find_program(APX_CLANG_TIDY_EXECUTABLE NAMES ${_apx_tidy_candidates})
    if(NOT APX_CLANG_TIDY_EXECUTABLE)
        message(FATAL_ERROR "APX_ENABLE_CLANG_TIDY is ON, but no matching clang-tidy executable was found (searched: ${_apx_tidy_candidates}).")
    endif()

    message(STATUS "Using clang-tidy: ${APX_CLANG_TIDY_EXECUTABLE}")
    set(CMAKE_C_CLANG_TIDY "${APX_CLANG_TIDY_EXECUTABLE}")
endif()

option(APX_BUILD_SERVER "Build the APX server executable" ${PROJECT_IS_TOP_LEVEL})
option(APX_BUILD_APPS "Build the APX CLI applications" ${PROJECT_IS_TOP_LEVEL})
option(APX_BUILD_EXAMPLES "Build the APX client examples" ${PROJECT_IS_TOP_LEVEL})
option(APX_INSTALL "Generate install targets for c-apx" ${PROJECT_IS_TOP_LEVEL})
option(APX_SERVER_ENABLE_SOCKET_EXTENSION "Enable Socket Server Extension" ON)
option(APX_SERVER_ENABLE_TEXT_LOG_EXTENSION "Enable Server Text Log Extension" ON)
option(APX_SERVER_ENABLE_MONITOR_EXTENSION "Enable Server Monitor Extension" ON)
option(APX_SERVER_ENABLE_TLS_EXTENSION "Enable Server TLS Extension" ON)
set(APX_SERVER_EXTENSION_DIRS "" CACHE STRING "Semicolon-separated list of out-of-tree APX server extension directories")
set(APX_SANITIZERS "" CACHE STRING "Comma-separated sanitizers to enable (for example: address,undefined or thread)")
set_property(CACHE APX_SANITIZERS PROPERTY STRINGS "" "address" "address,undefined" "thread")

if(WIN32)
    set(APX_COMPRESSION_BACKEND_DEFAULT "miniz")
else()
    set(APX_COMPRESSION_BACKEND_DEFAULT "zlib")
endif()
set(APX_COMPRESSION_BACKEND "${APX_COMPRESSION_BACKEND_DEFAULT}" CACHE STRING "Compression backend for APX definitions (zlib or miniz)")
set_property(CACHE APX_COMPRESSION_BACKEND PROPERTY STRINGS "zlib" "miniz")

if(NOT APX_COMPRESSION_BACKEND STREQUAL "zlib" AND NOT APX_COMPRESSION_BACKEND STREQUAL "miniz")
    message(FATAL_ERROR "Invalid APX_COMPRESSION_BACKEND '${APX_COMPRESSION_BACKEND}'. Must be 'zlib' or 'miniz'.")
endif()

if(APX_SANITIZERS)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        add_compile_options(-fsanitize=${APX_SANITIZERS} -fno-omit-frame-pointer)
        add_link_options(-fsanitize=${APX_SANITIZERS})
    else()
        message(FATAL_ERROR "APX_SANITIZERS is only supported with GCC or Clang")
    endif()
endif()

if (LEAK_CHECK)
    message(STATUS "LEAK_CHECK=${LEAK_CHECK} (C-APX)")
endif()

if (UNIT_TEST OR MSVC)
    set(BUILD_SHARED_LIB_DEFAULT OFF) #We still have some work to do before enabling DLL builds on Windows
else()
    set(BUILD_SHARED_LIB_DEFAULT ON)
endif()

option(BUILD_SHARED_LIBS "Build ${PROJECT_NAME} as a shared library." ${BUILD_SHARED_LIB_DEFAULT})

if(BUILD_SHARED_LIBS)
    set(LIBRARY_TYPE SHARED)
else()
    set(LIBRARY_TYPE STATIC)
endif()
message(STATUS "LIBRARY_TYPE=${LIBRARY_TYPE}")

configure_file(cmake/apx_version.h.in "${CMAKE_CURRENT_BINARY_DIR}/apx_version.h")

set(CMAKE_THREAD_PREFER_PTHREAD TRUE)
set(THREADS_PREFER_PTHREAD_FLAG TRUE)
find_package(Threads REQUIRED)

### apx unit tests

set (APX_COMMON_TEST_SUITE
    apx_core/test/testsuite_attribute_parser.c
    apx_core/test/testsuite_byte_port_map.c
    apx_core/test/testsuite_client_socket_connection.c
    apx_core/test/testsuite_client_socket_monitor_connection.c
    apx_core/test/testsuite_client_test_connection.c
    apx_core/test/testsuite_client.c
    apx_core/test/testsuite_compiler_pack.c
    apx_core/test/testsuite_compiler_unpack.c
    apx_core/test/testsuite_compress.c
    apx_core/test/testsuite_computation.c
    apx_core/test/testsuite_crypto.c
    apx_core/test/testsuite_data_element.c
    apx_core/test/testsuite_file_info.c
    apx_core/test/testsuite_file_manager.c
    apx_core/test/testsuite_file_manager_receiver.c
    apx_core/test/testsuite_file_map.c
    apx_core/test/testsuite_file.c
    apx_core/test/testsuite_node_cache.c
    apx_core/test/testsuite_node_cache_codec.c
    apx_core/test/testsuite_node_data.c
    apx_core/test/testsuite_node_manager_client.c
    apx_core/test/testsuite_node_manager_server.c
    apx_core/test/testsuite_node.c
    apx_core/test/testsuite_parser.c
    apx_core/test/testsuite_port_connection_change_entry.c
    apx_core/test/testsuite_port_connector_change_table.c
    apx_core/test/testsuite_port_signature_map.c
    apx_core/test/testsuite_program_decoder.c
    apx_core/test/testsuite_program_encoder.c
    apx_core/test/testsuite_remotefile.c
    apx_core/test/testsuite_server_connection.c
    apx_core/test/testsuite_server.c
    apx_core/test/testsuite_signature_parser.c
    apx_core/test/testsuite_static_node.c
    apx_core/test/testsuite_util.c
    apx_core/test/testsuite_vm_deserializer.c
    apx_core/test/testsuite_vm_serializer.c
    apx_core/test/testsuite_vm_pack.c
    apx_core/test/testsuite_vm_unpack.c
)

# apx_core library

set (APX_COMMON_HEADERS
    apx_core/include/apx/apx.h
    apx_core/include/apx/attribute_parser.h
    apx_core/include/apx/byte_port_map.h
    apx_core/include/apx/cfg.h
    apx_core/include/apx/client_connection.h
    apx_core/include/apx/client_internal.h
    apx_core/include/apx/client_test_connection.h
    apx_core/include/apx/client.h
    apx_core/include/apx/command.h
    apx_core/include/apx/compress.h
    apx_core/include/apx/compiler.h
    apx_core/include/apx/crypto.h
    apx_core/include/apx/computation.h
    apx_core/include/apx/connection_base.h
    apx_core/include/apx/connection_interface.h
    apx_core/include/apx/connection_manager.h
    apx_core/include/apx/data_element.h
    apx_core/include/apx/data_signature.h
    apx_core/include/apx/data_type.h
    apx_core/include/apx/decoder.h
    apx_core/include/apx/deserializer.h
    apx_core/include/apx/error.h
    apx_core/include/apx/event_listener.h
    apx_core/include/apx/event_loop.h
    apx_core/include/apx/event.h
    apx_core/include/apx/file_info.h
    apx_core/include/apx/file_manager_defs.h
    apx_core/include/apx/file_manager_receiver.h
    apx_core/include/apx/file_manager_shared.h
    apx_core/include/apx/file_manager_worker.h
    apx_core/include/apx/file_manager.h
    apx_core/include/apx/file_map.h
    apx_core/include/apx/file.h
    apx_core/include/apx/node_cache.h
    apx_core/include/apx/node_cache_codec.h
    apx_core/include/apx/node_data.h
    apx_core/include/apx/node_instance.h
    apx_core/include/apx/node_manager.h
    apx_core/include/apx/node.h
    apx_core/include/apx/numheader.h
    apx_core/include/apx/parser_base.h
    apx_core/include/apx/parser.h
    apx_core/include/apx/port_attribute.h
    apx_core/include/apx/port_connector_change_entry.h
    apx_core/include/apx/port_connector_change_ref.h
    apx_core/include/apx/port_connector_change_table.h
    apx_core/include/apx/port_connector_list.h
    apx_core/include/apx/port_instance.h
    apx_core/include/apx/port_signature_map_entry.h
    apx_core/include/apx/port_signature_map.h
    apx_core/include/apx/port.h
    apx_core/include/apx/program.h
    apx_core/include/apx/program_decoder.h
    apx_core/include/apx/program_encoder.h
    apx_core/include/apx/remotefile_cfg.h
    apx_core/include/apx/remotefile.h
    apx_core/include/apx/serializer.h
    apx_core/include/apx/server_connection.h
    apx_core/include/apx/server_extension.h
    apx_core/include/apx/server_test_connection.h
    apx_core/include/apx/server.h
    apx_core/include/apx/signature_parser.h
    apx_core/include/apx/socket_client_connection.h
    apx_core/include/apx/static_node.h
    apx_core/include/apx/stream.h
    apx_core/include/apx/type_attribute.h
    apx_core/include/apx/types.h
    apx_core/include/apx/util.h
    apx_core/include/apx/vm_common.h
    apx_core/include/apx/vm_defs.h
    apx_core/include/apx/vm.h
)

set (APX_COMMON_SOURCES
    apx_core/src/attribute_parser.c
    apx_core/src/byte_port_map.c
    apx_core/src/client_connection.c
    apx_core/src/client_test_connection.c
    apx_core/src/client.c
    apx_core/src/command.c
    apx_core/src/compiler.c
    apx_core/src/compress.c
    apx_core/src/crypto.c
    apx_core/src/computation.c
    apx_core/src/connection_base.c
    apx_core/src/connection_interface.c
    apx_core/src/connection_manager.c
    apx_core/src/data_element.c
    apx_core/src/data_signature.c
    apx_core/src/data_type.c
    apx_core/src/program_decoder.c
    apx_core/src/program_encoder.c
    apx_core/src/deserializer.c
    apx_core/src/event_listener.c
    apx_core/src/event_loop.c
    apx_core/src/file_info.c
    apx_core/src/file.c
    apx_core/src/file_manager_receiver.c
    apx_core/src/file_manager_shared.c
    apx_core/src/file_manager_worker.c
    apx_core/src/file_manager.c
    apx_core/src/file_map.c
    apx_core/src/event.c
    apx_core/src/node_cache.c
    apx_core/src/node_cache_codec.c
    apx_core/src/node_data.c
    apx_core/src/node_instance.c
    apx_core/src/node_manager.c
    apx_core/src/node.c
    apx_core/src/numheader.c
    apx_core/src/parser_base.c
    apx_core/src/parser.c
    apx_core/src/port_attribute.c
    apx_core/src/port_connector_change_entry.c
    apx_core/src/port_connector_change_ref.c
    apx_core/src/port_connector_change_table.c
    apx_core/src/port_connector_list.c
    apx_core/src/port_instance.c
    apx_core/src/port_signature_map_entry.c
    apx_core/src/port_signature_map.c
    apx_core/src/port.c
    apx_core/src/program.c
    apx_core/src/remotefile.c
    apx_core/src/serializer.c
    apx_core/src/server_connection.c
    apx_core/src/server_extension.c
    apx_core/src/server_test_connection.c
    apx_core/src/server.c
    apx_core/src/signature_parser.c
    apx_core/src/socket_client_connection.c
    apx_core/src/static_node.c
    apx_core/src/stream.c
    apx_core/src/type_attribute.c
    apx_core/src/util.c
    apx_core/src/vm.c
    apx_core/src/vm_common.c
)

## Submodule include
add_subdirectory(adt EXCLUDE_FROM_ALL)
add_subdirectory(bstr EXCLUDE_FROM_ALL)
add_subdirectory(cutil EXCLUDE_FROM_ALL)
add_subdirectory(dtl_json EXCLUDE_FROM_ALL)
add_subdirectory(dtl_type EXCLUDE_FROM_ALL)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(DISABLE_PACKAGE_CONFIG_AND_INSTALL ON CACHE BOOL "" FORCE)
set(MBEDTLS_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/mbedtls_config.h" CACHE FILEPATH "Mbed TLS config file (overrides default)." FORCE)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(_SAVED_C_CLANG_TIDY "${CMAKE_C_CLANG_TIDY}")
set(_SAVED_CXX_CLANG_TIDY "${CMAKE_CXX_CLANG_TIDY}")
set(CMAKE_C_CLANG_TIDY "")
set(CMAKE_CXX_CLANG_TIDY "")
if(MSVC)
    get_directory_property(_SAVED_DIR_COMPILE_OPTIONS COMPILE_OPTIONS)
    set(_MBEDTLS_DIR_COMPILE_OPTIONS ${_SAVED_DIR_COMPILE_OPTIONS})
    list(REMOVE_ITEM _MBEDTLS_DIR_COMPILE_OPTIONS "/W4" "-W4" "/analyze" "-analyze")
    set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_MBEDTLS_DIR_COMPILE_OPTIONS}")
endif()
add_subdirectory(mbedtls EXCLUDE_FROM_ALL SYSTEM)
if(TARGET mbedtls)
    foreach(_mbed_target mbedtls mbedx509 mbedcrypto)
        if(TARGET ${_mbed_target})
            if(NOT MSVC)
                target_compile_options(${_mbed_target} PRIVATE -w)
            endif()
        endif()
    endforeach()
endif()

if(MSVC)
    set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_SAVED_DIR_COMPILE_OPTIONS}")
endif()
set(CMAKE_C_CLANG_TIDY "${_SAVED_C_CLANG_TIDY}")
set(CMAKE_CXX_CLANG_TIDY "${_SAVED_CXX_CLANG_TIDY}")

add_subdirectory(msocket EXCLUDE_FROM_ALL)

get_directory_property(ADT_HEADER_LIST DIRECTORY adt DEFINITION ADT_HEADER_LIST)
get_directory_property(ADT_SOURCE_LIST DIRECTORY adt DEFINITION ADT_SOURCE_LIST)
get_directory_property(BSTR_HEADER_LIST DIRECTORY bstr DEFINITION BSTR_HEADER_LIST)
get_directory_property(BSTR_SOURCE_LIST DIRECTORY bstr DEFINITION BSTR_SOURCE_LIST)
get_directory_property(CUTIL_HEADER_LIST DIRECTORY cutil DEFINITION CUTIL_HEADER_LIST)
get_directory_property(CUTIL_SOURCE_LIST DIRECTORY cutil DEFINITION CUTIL_SOURCE_LIST)
list(FILTER CUTIL_HEADER_LIST EXCLUDE REGEX "sha256")
list(FILTER CUTIL_SOURCE_LIST EXCLUDE REGEX "sha256")
get_directory_property(BYTE_ORDER_VALUE DIRECTORY cutil DEFINITION BYTE_ORDER_VALUE)
get_directory_property(DTL_JSON_HEADER_LIST DIRECTORY dtl_json DEFINITION DTL_JSON_HEADER_LIST)
get_directory_property(DTL_JSON_SOURCE_LIST DIRECTORY dtl_json DEFINITION DTL_JSON_SOURCE_LIST)
get_directory_property(DTL_TYPE_HEADER_LIST DIRECTORY dtl_type DEFINITION DTL_TYPE_HEADER_LIST)
get_directory_property(DTL_TYPE_SOURCE_LIST DIRECTORY dtl_type DEFINITION DTL_TYPE_SOURCE_LIST)
get_directory_property(MSOCKET_HEADERS DIRECTORY msocket DEFINITION MSOCKET_HEADERS)
get_directory_property(MSOCKET_SOURCES DIRECTORY msocket DEFINITION MSOCKET_SOURCES)


add_library(apx_core ${LIBRARY_TYPE}
            ${ADT_HEADER_LIST}
            ${ADT_SOURCE_LIST}
            ${APX_COMMON_HEADERS}
            ${APX_COMMON_SOURCES}
            ${BSTR_HEADER_LIST}
            ${BSTR_SOURCE_LIST}
            ${CUTIL_HEADER_LIST}
            ${CUTIL_SOURCE_LIST}
            ${DTL_JSON_HEADER_LIST}
            ${DTL_JSON_SOURCE_LIST}
            ${DTL_TYPE_HEADER_LIST}
            ${DTL_TYPE_SOURCE_LIST}
            ${MSOCKET_HEADERS}
            ${MSOCKET_SOURCES}
)

add_library(apx::apx_core ALIAS apx_core)
target_compile_features(apx_core PUBLIC c_std_99)

if(DEFINED BYTE_ORDER_VALUE)
    target_compile_definitions(apx_core PRIVATE PLATFORM_BYTE_ORDER=${BYTE_ORDER_VALUE})
endif()
if (UNIT_TEST)
    target_compile_definitions(apx_core PUBLIC UNIT_TEST)
endif()
if (LEAK_CHECK)
    target_compile_definitions(apx_core PUBLIC MEM_LEAK_CHECK)
endif()

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${APX_COMMON_HEADERS} ${APX_COMMON_SOURCES})

#Enable later once all needed symbols have been chosen for shared library export
#target_compile_options(apx_core PRIVATE -fvisibility=hidden)

set(_APX_BUNDLED_STATIC_DEPS "")
set(APX_CONFIG_NEEDS_ZLIB FALSE)
set(APX_CONFIG_NEEDS_EXTERNAL_MINIZ FALSE)
set(_APX_MINIZ_FETCHED FALSE)

target_link_libraries(apx_core PRIVATE Threads::Threads)
if(TARGET mbedtls)
    target_compile_definitions(apx_core PUBLIC MSOCKET_ENABLE_TLS)
    if(BUILD_SHARED_LIBS)
        target_link_libraries(apx_core PRIVATE
            $<BUILD_INTERFACE:mbedtls>
            $<BUILD_INTERFACE:mbedx509>
            $<BUILD_INTERFACE:mbedcrypto>
        )
    else()
        target_link_libraries(apx_core PRIVATE mbedtls mbedx509 mbedcrypto)
        list(APPEND _APX_BUNDLED_STATIC_DEPS mbedtls mbedx509 mbedcrypto)
        if(TARGET everest)
            list(APPEND _APX_BUNDLED_STATIC_DEPS everest)
        endif()
        if(TARGET p256m)
            list(APPEND _APX_BUNDLED_STATIC_DEPS p256m)
        endif()
    endif()
else()
    if(BUILD_SHARED_LIBS)
        target_link_libraries(apx_core PRIVATE $<BUILD_INTERFACE:mbedcrypto>)
    else()
        target_link_libraries(apx_core PRIVATE mbedcrypto)
        list(APPEND _APX_BUNDLED_STATIC_DEPS mbedcrypto)
        if(TARGET everest)
            list(APPEND _APX_BUNDLED_STATIC_DEPS everest)
        endif()
        if(TARGET p256m)
            list(APPEND _APX_BUNDLED_STATIC_DEPS p256m)
        endif()
    endif()
endif()
if(WIN32)
    target_link_libraries(apx_core PUBLIC ws2_32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(apx_core PUBLIC _DEFAULT_SOURCE)
endif()

if(APX_COMPRESSION_BACKEND STREQUAL "zlib")
    find_package(ZLIB REQUIRED)
    target_link_libraries(apx_core PRIVATE ZLIB::ZLIB)
    target_compile_definitions(apx_core PRIVATE APX_COMPRESSION_BACKEND_ZLIB)
    if(NOT BUILD_SHARED_LIBS)
        set(APX_CONFIG_NEEDS_ZLIB TRUE)
    endif()
    message(STATUS "APX Compression backend: zlib (${ZLIB_VERSION_STRING})")
elseif(APX_COMPRESSION_BACKEND STREQUAL "miniz")
    find_package(miniz CONFIG QUIET)
    if(NOT TARGET miniz::miniz AND NOT TARGET miniz)
        include(FetchContent)
        set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
        set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
        set(AMALGAMATE_SOURCES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            miniz
            URL https://github.com/richgel999/miniz/archive/refs/tags/3.1.2.tar.gz
            URL_HASH SHA256=98468f8924934b723276680f85238b6c78bf1f8b49b4459cc9b7214a20e2e9fb
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        set(_SAVED_C_CLANG_TIDY "${CMAKE_C_CLANG_TIDY}")
        set(_SAVED_CXX_CLANG_TIDY "${CMAKE_CXX_CLANG_TIDY}")
        set(CMAKE_C_CLANG_TIDY "")
        set(CMAKE_CXX_CLANG_TIDY "")
        if(MSVC)
            get_directory_property(_SAVED_DIR_COMPILE_OPTIONS COMPILE_OPTIONS)
            set(_MINIZ_DIR_COMPILE_OPTIONS ${_SAVED_DIR_COMPILE_OPTIONS})
            list(REMOVE_ITEM _MINIZ_DIR_COMPILE_OPTIONS "/W4" "-W4" "/analyze" "-analyze")
            set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_MINIZ_DIR_COMPILE_OPTIONS}")
        endif()
        FetchContent_MakeAvailable(miniz)
        if(MSVC)
            set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_SAVED_DIR_COMPILE_OPTIONS}")
        endif()
        set(CMAKE_C_CLANG_TIDY "${_SAVED_C_CLANG_TIDY}")
        set(CMAKE_CXX_CLANG_TIDY "${_SAVED_CXX_CLANG_TIDY}")
        set(_APX_MINIZ_FETCHED TRUE)
    endif()
    if(_APX_MINIZ_FETCHED AND TARGET miniz)
        set_target_properties(miniz PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "$<BUILD_INTERFACE:${miniz_SOURCE_DIR}>;$<BUILD_INTERFACE:${miniz_BINARY_DIR}>"
        )
        if(BUILD_SHARED_LIBS)
            target_link_libraries(apx_core PRIVATE $<BUILD_INTERFACE:miniz>)
        else()
            target_link_libraries(apx_core PRIVATE miniz)
            list(APPEND _APX_BUNDLED_STATIC_DEPS miniz)
        endif()
    elseif(TARGET miniz::miniz)
        target_link_libraries(apx_core PRIVATE miniz::miniz)
        if(NOT BUILD_SHARED_LIBS)
            set(APX_CONFIG_NEEDS_EXTERNAL_MINIZ TRUE)
        endif()
    elseif(TARGET miniz)
        target_link_libraries(apx_core PRIVATE miniz)
        if(NOT BUILD_SHARED_LIBS)
            set(APX_CONFIG_NEEDS_EXTERNAL_MINIZ TRUE)
        endif()
    else()
        message(FATAL_ERROR "Could not find or build miniz library")
    endif()
    if(TARGET miniz)
        if(NOT MSVC)
            target_compile_options(miniz PRIVATE -w)
        endif()
    endif()
    target_compile_definitions(apx_core PRIVATE APX_COMPRESSION_BACKEND_MINIZ)
    message(STATUS "APX Compression backend: miniz")
endif()

target_include_directories(apx_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/adt/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/apx_core/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/bstr/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/cutil/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/dtl_type/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/dtl_json/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/msocket/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/apx/deps>
)
target_include_directories(apx_core PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/msocket/source"
)

set_target_properties(apx_core PROPERTIES VERSION ${apx_core_VERSION} SOVERSION ${apx_core_VERSION_MAJOR})

if(APX_INSTALL AND NOT UNIT_TEST)
    include(CMakePackageConfigHelpers)

    install(
        TARGETS apx_core
        EXPORT apxTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )

    if(_APX_BUNDLED_STATIC_DEPS)
        set_target_properties(${_APX_BUNDLED_STATIC_DEPS} PROPERTIES EXCLUDE_FROM_ALL FALSE)
        add_dependencies(apx_core ${_APX_BUNDLED_STATIC_DEPS})
        install(
            TARGETS ${_APX_BUNDLED_STATIC_DEPS}
            EXPORT apxTargets
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}/apx"
            LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/apx"
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        )
    endif()

    install(
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/apx_core/include/apx/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/apx"
        FILES_MATCHING PATTERN "*.h"
    )

    set(_APX_INSTALL_DEP_HEADERS
        "${CMAKE_CURRENT_SOURCE_DIR}/apx_core/include/osmacro.h"
        ${ADT_HEADER_LIST}
        ${BSTR_HEADER_LIST}
        ${CUTIL_HEADER_LIST}
        ${DTL_JSON_HEADER_LIST}
        ${DTL_TYPE_HEADER_LIST}
        ${MSOCKET_HEADERS}
    )
    list(FILTER _APX_INSTALL_DEP_HEADERS EXCLUDE REGEX "testsocket|msocket_tls_internal")

    install(
        FILES ${_APX_INSTALL_DEP_HEADERS}
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/apx/deps"
    )

    install(
        EXPORT apxTargets
        FILE apxTargets.cmake
        NAMESPACE apx::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/apx"
    )

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/apxConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/apxConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/apx"
    )

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/apxConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMinorVersion
    )

    install(
        FILES
            "${CMAKE_CURRENT_BINARY_DIR}/apxConfig.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/apxConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/apx"
    )

    # Generate pkg-config metadata (apx_core.pc)
    set(APX_PC_CFLAGS "")
    if(TARGET mbedtls)
        string(APPEND APX_PC_CFLAGS " -DMSOCKET_ENABLE_TLS")
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        string(APPEND APX_PC_CFLAGS " -D_DEFAULT_SOURCE")
    endif()
    set(APX_PC_REQUIRES_PRIVATE "")
    if(BUILD_SHARED_LIBS)
        set(APX_PC_LIBS "-L\${libdir} -lapx_core")
        set(APX_PC_LIBS_PRIVATE "-lpthread")
        if(APX_COMPRESSION_BACKEND STREQUAL "zlib")
            set(APX_PC_REQUIRES_PRIVATE "zlib")
        endif()
    else()
        set(_apx_pc_static_libs "-L\${libdir} -lapx_core")
        if(_APX_BUNDLED_STATIC_DEPS)
            string(APPEND _apx_pc_static_libs " -L\${libdir}/apx")
            foreach(_dep IN LISTS _APX_BUNDLED_STATIC_DEPS)
                string(APPEND _apx_pc_static_libs " -l${_dep}")
            endforeach()
        endif()
        if(APX_COMPRESSION_BACKEND STREQUAL "zlib")
            string(APPEND _apx_pc_static_libs " -lz")
            set(APX_PC_REQUIRES_PRIVATE "zlib")
        elseif(APX_CONFIG_NEEDS_EXTERNAL_MINIZ)
            string(APPEND _apx_pc_static_libs " -lminiz")
        endif()
        if(WIN32)
            string(APPEND _apx_pc_static_libs " -lws2_32 -lbcrypt")
        else()
            string(APPEND _apx_pc_static_libs " -lpthread")
        endif()
        set(APX_PC_LIBS "${_apx_pc_static_libs}")
        set(APX_PC_LIBS_PRIVATE "")
    endif()

    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/apx_core.pc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/apx_core.pc"
        @ONLY
    )

    install(
        FILES "${CMAKE_CURRENT_BINARY_DIR}/apx_core.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig"
    )
endif()

### Extensions (required only for apx-server or unit tests)
if(APX_BUILD_SERVER OR UNIT_TEST)
    add_subdirectory(extension)

    ### Out-of-tree Extensions
    set(APX_REGISTERED_EXTENSION_NAMES "")
    foreach(ext_dir IN LISTS APX_SERVER_EXTENSION_DIRS)
        if(IS_DIRECTORY "${ext_dir}")
            cmake_path(GET ext_dir FILENAME ext_name)
            if(ext_name IN_LIST APX_REGISTERED_EXTENSION_NAMES)
                message(FATAL_ERROR "Duplicate extension directory name '${ext_name}' in APX_SERVER_EXTENSION_DIRS: ${ext_dir}")
            endif()
            list(APPEND APX_REGISTERED_EXTENSION_NAMES "${ext_name}")
            add_subdirectory("${ext_dir}" "${CMAKE_CURRENT_BINARY_DIR}/custom_extensions/${ext_name}")
        else()
            message(FATAL_ERROR "APX_SERVER_EXTENSION_DIRS contains non-existent directory: ${ext_dir}")
        endif()
    endforeach()

    # Generate extensions_cfg.c based on all registered in-tree and out-of-tree extensions
    set(GENERATED_EXTENSIONS_CFG "${CMAKE_CURRENT_BINARY_DIR}/extensions_cfg.c")
    apx_generate_server_extension_registry("${GENERATED_EXTENSIONS_CFG}")
endif()

### Applications & Examples
if(NOT UNIT_TEST)
    if(APX_BUILD_APPS)
        add_subdirectory(app/apx_node)
        add_subdirectory(app/apx_control)
        add_subdirectory(app/apx_perf_test)
        add_subdirectory(app/apx_sign)
        add_subdirectory(app/apx_mon)
        add_subdirectory(app/apx_log)
    endif()
    if(APX_BUILD_EXAMPLES)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_CONFIGURATION_TYPES)
            add_subdirectory(example/simple_client)
            add_subdirectory(example/static_nodes)
        endif()
    endif()
endif()
if(APX_BUILD_SERVER)
    add_subdirectory(app/apx_server)
endif()

### Testing
find_program(PYTEST_EXECUTABLE
    NAMES pytest pytest.exe
    HINTS
        "${CMAKE_CURRENT_SOURCE_DIR}/.venv/bin"
        "${CMAKE_CURRENT_SOURCE_DIR}/.venv/Scripts"
        "$ENV{VIRTUAL_ENV}/bin"
        "$ENV{VIRTUAL_ENV}/Scripts"
)

if(PYTEST_EXECUTABLE)
    message(STATUS "Found pytest: ${PYTEST_EXECUTABLE}")
endif()

if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    if(UNIT_TEST OR PYTEST_EXECUTABLE)
        enable_testing()
    endif()

    if (UNIT_TEST)
        add_executable(apx_unit
            apx_core/test/test_main.c
            ${APX_COMMON_TEST_SUITE}
            extension/apx_socket_extension/test/testsuite_server_socket_connection.c
            extension/apx_socket_extension/test/testsuite_socket_server_extension.c
            extension/apx_text_log_extension/test/testsuite_server_text_log.c
            extension/apx_monitor_extension/test/testsuite_monitor_extension.c
            app/apx_mon/src/apx_diag_client_notification.c
            app/apx_mon/src/apx_diag_client_file.c
            app/apx_mon/test/testsuite_diag_client_file.c
            app/apx_mon/test/testsuite_diag_client_notification.c
            app/apx_log/src/apx_log_file.c
            app/apx_log/src/apx_log_event.c
            app/apx_log/test/testsuite_log_file.c
            app/apx_log/test/testsuite_log_event.c
            app/apx_server/src/server_cfg.c
            ${GENERATED_EXTENSIONS_CFG}
            app/apx_server/test/testsuite_server_cfg.c
            example/static_nodes/simple_client/src/ApxNode_SimpleClient.c
            example/static_nodes/reference_nodes/src/ApxNode_RefProvider.c
            example/static_nodes/reference_nodes/src/ApxNode_RefConsumer.c
            example/static_nodes/dynamic_bytes/src/ApxNode_DynBytes.c
            example/static_nodes/one_way_polled/src/ApxNode_TempSensor.c
            example/static_nodes/one_way_polled/src/ApxNode_TempDisplay.c
            example/static_nodes/test/testsuite_reference_static_nodes.c
            example/static_nodes/test/testsuite_dyn_bytes_static_node.c
            example/static_nodes/test/testsuite_one_way_static_nodes.c
        )
        get_property(APX_SERVER_EXT_LIBS GLOBAL PROPERTY APX_SERVER_REGISTERED_TARGETS)
        target_link_libraries(apx_unit PRIVATE
            apx_core
            ${APX_SERVER_EXT_LIBS}
            cutest
            Threads::Threads
        )
        target_include_directories(apx_unit PRIVATE
            "${PROJECT_BINARY_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/apx_core/test"
            "${CMAKE_CURRENT_SOURCE_DIR}/app/apx_mon/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/app/apx_log/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/app/apx_server/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/example/static_nodes/simple_client/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/example/static_nodes/reference_nodes/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/example/static_nodes/dynamic_bytes/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/example/static_nodes/one_way_polled/include"
        )
        target_compile_definitions(apx_unit PRIVATE UNIT_TEST)

        if (LEAK_CHECK)
            target_compile_definitions(apx_unit PRIVATE MEM_LEAK_CHECK)
            target_link_libraries(apx_unit PRIVATE cutil)
        endif()

        add_test(NAME apx_unit_test COMMAND apx_unit)
        set_tests_properties(apx_unit_test PROPERTIES
            PASS_REGULAR_EXPRESSION "OK \\([0-9]+ tests\\)"
            LABELS "unit"
        )
    endif()

    if(NOT UNIT_TEST AND PYTEST_EXECUTABLE)
        add_test(NAME apx_integration_test
            COMMAND "${PYTEST_EXECUTABLE}" "-v"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        )
        set_tests_properties(apx_integration_test PROPERTIES
            ENVIRONMENT "APX_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "integration"
        )
    endif()
endif()
###
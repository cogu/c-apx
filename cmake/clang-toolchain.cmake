# Clang toolchain file with automatic version detection (C and C++).
# Searches for clang-22 / clang++-22, clang-21 / clang++-21, and unversioned clang / clang++ in order.
# Pass -DAPX_CLANG_VERSION=<major> (for example: 21 or 22) to pin a specific version.

set(APX_CLANG_VERSION "" CACHE STRING "Pin a specific Clang major version (for example: 21 or 22); leave empty to auto-detect")

if(NOT DEFINED CMAKE_C_COMPILER OR CMAKE_C_COMPILER STREQUAL "")
    if(APX_CLANG_VERSION)
        set(_apx_clang_c_candidates "clang-${APX_CLANG_VERSION}")
    else()
        set(_apx_clang_c_candidates clang-22 clang-21 clang)
    endif()

    find_program(_apx_clang_c_compiler NAMES ${_apx_clang_c_candidates})
    if(NOT _apx_clang_c_compiler)
        if(APX_CLANG_VERSION)
            message(FATAL_ERROR "Requested compiler 'clang-${APX_CLANG_VERSION}' was not found in PATH.")
        else()
            message(FATAL_ERROR "No suitable Clang C compiler found in PATH (searched: ${_apx_clang_c_candidates}).")
        endif()
    endif()

    set(CMAKE_C_COMPILER "${_apx_clang_c_compiler}" CACHE FILEPATH "C compiler" FORCE)
endif()

if(NOT DEFINED CMAKE_CXX_COMPILER OR CMAKE_CXX_COMPILER STREQUAL "")
    if(APX_CLANG_VERSION)
        set(_apx_clang_cxx_candidates "clang++-${APX_CLANG_VERSION}")
    else()
        set(_apx_clang_cxx_candidates clang++-22 clang++-21 clang++)
    endif()

    find_program(_apx_clang_cxx_compiler NAMES ${_apx_clang_cxx_candidates})
    if(_apx_clang_cxx_compiler)
        set(CMAKE_CXX_COMPILER "${_apx_clang_cxx_compiler}" CACHE FILEPATH "C++ compiler" FORCE)
    endif()
endif()

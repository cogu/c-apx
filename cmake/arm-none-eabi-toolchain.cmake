# Bare-metal ARM Cortex-M cross-compilation toolchain file for APX-ES.
#
# Usage (standalone libapx_es.a build):
#   # Arduino Zero (ATSAMD21G18, Cortex-M0+)
#   cmake -S apx_es -B build/arm-m0plus -G Ninja \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi-toolchain.cmake \
#       -DAPX_ARM_CPU=cortex-m0plus
#   cmake --build build/arm-m0plus
#   arm-none-eabi-size --totals build/arm-m0plus/libapx_es.a
#
#   # Arduino Due (ATSAM3X8E, Cortex-M3)
#   cmake -S apx_es -B build/arm-m3 -G Ninja \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi-toolchain.cmake \
#       -DAPX_ARM_CPU=cortex-m3
#   cmake --build build/arm-m3
#   arm-none-eabi-size --totals build/arm-m3/libapx_es.a

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

# Skip executable link checks during compiler identification on bare-metal targets
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(APX_ARM_CPU "cortex-m0plus" CACHE STRING
    "Target ARM Cortex-M CPU (e.g. cortex-m0plus for Arduino Zero, cortex-m3 for Arduino Due, cortex-m4, cortex-m7)")
set_property(CACHE APX_ARM_CPU PROPERTY STRINGS "cortex-m0plus" "cortex-m3" "cortex-m4" "cortex-m7")

find_program(CMAKE_C_COMPILER NAMES arm-none-eabi-gcc REQUIRED)
find_program(CMAKE_AR NAMES arm-none-eabi-ar REQUIRED)
find_program(CMAKE_OBJCOPY NAMES arm-none-eabi-objcopy)
find_program(CMAKE_SIZE NAMES arm-none-eabi-size)

set(_apx_arm_common_flags "-mcpu=${APX_ARM_CPU} -mthumb -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-function")
set(CMAKE_C_FLAGS_INIT "${_apx_arm_common_flags} -Os")
set(CMAKE_C_FLAGS_DEBUG_INIT "-Og -g3")
set(CMAKE_C_FLAGS_RELEASE_INIT "-Os -DNDEBUG")
set(CMAKE_C_FLAGS_MINSIZEREL_INIT "-Os -DNDEBUG")

# ARM Cortex-M targets are little-endian
add_compile_definitions(PLATFORM_BYTE_ORDER=0)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

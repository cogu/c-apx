# Zero-heap and zero-OS symbol verification script for libapx_es.a
# Usage: cmake -DNM_EXECUTABLE=/usr/bin/nm -DTARGET_FILE=/path/to/libapx_es.a -P cmake/check_zero_heap.cmake

if(NOT DEFINED NM_EXECUTABLE OR NOT DEFINED TARGET_FILE)
    message(FATAL_ERROR "NM_EXECUTABLE and TARGET_FILE must be provided")
endif()

if(NOT EXISTS "${TARGET_FILE}")
    message(FATAL_ERROR "Target archive does not exist: ${TARGET_FILE}")
endif()

execute_process(
    COMMAND "${NM_EXECUTABLE}" -u "${TARGET_FILE}"
    RESULT_VARIABLE nm_rc
    OUTPUT_VARIABLE nm_out
    ERROR_VARIABLE nm_err
)

if(NOT nm_rc EQUAL 0)
    message(FATAL_ERROR "nm failed (${nm_rc}): ${nm_err}")
endif()

set(FORBIDDEN_PATTERNS
    "\\bmalloc\\b"
    "\\bcalloc\\b"
    "\\brealloc\\b"
    "\\bfree\\b"
    "\\bstrdup\\b"
    "\\bstrndup\\b"
    "\\bprintf\\b"
    "\\bfprintf\\b"
    "\\bsprintf\\b"
    "\\bsnprintf\\b"
    "\\bpthread_"
    "\\b__assert_fail\\b"
)

set(VIOLATIONS "")
string(REPLACE "\n" ";" nm_lines "${nm_out}")
foreach(line IN LISTS nm_lines)
    foreach(pat IN LISTS FORBIDDEN_PATTERNS)
        if(line MATCHES "${pat}")
            list(APPEND VIOLATIONS "${line} (matched ${pat})")
        endif()
    endforeach()
endforeach()

if(VIOLATIONS)
    string(REPLACE ";" "\n  " violations_str "${VIOLATIONS}")
    message(FATAL_ERROR "Zero-heap / zero-OS gate FAILED for ${TARGET_FILE}:\n  ${violations_str}")
endif()

message(STATUS "Zero-heap / zero-OS symbol gate PASSED for ${TARGET_FILE}")

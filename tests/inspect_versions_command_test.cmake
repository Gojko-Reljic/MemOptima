function(check_report artifact golden)
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "tests/fixtures/${artifact}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/${golden}" expected)
    if(NOT status EQUAL 0 OR NOT error STREQUAL "" OR NOT report STREQUAL expected)
        message(FATAL_ERROR "Unexpected report for ${artifact}: ${status} ${error}\n${report}")
    endif()
endfunction()

check_report(inspect_v1.jsonl inspect_v1.txt)
check_report(schema_v2.jsonl inspect_v2.txt)

# Cover an empty v1 sample even when the live sampling test discovers containers.
string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef suffix)
set(path "${CMAKE_CURRENT_BINARY_DIR}/inspect-v1-${suffix}.jsonl")
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/fixtures/inspect_v1.jsonl" records)
list(GET records 1 sample)
string(JSON empty_sample SET "${sample}" containers "[]")
string(REPLACE "\n" "" empty_sample "${empty_sample}")
list(GET records 0 start)
list(GET records 2 finish)
file(WRITE "${path}" "${start}\n${empty_sample}\n${finish}\n")
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "${path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
file(REMOVE "${path}")
if(NOT status EQUAL 0 OR NOT error STREQUAL "" OR NOT report MATCHES "Completed samples: 1\n"
    OR NOT report MATCHES "Containers\n  None\n" OR report MATCHES "legacy schema-v1 rules|highest_risk=")
    message(FATAL_ERROR "Unexpected empty v1 report: ${error}\n${report}")
endif()

file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/fixtures/schema_v2.jsonl" start LIMIT_COUNT 1)
set(path "${CMAKE_CURRENT_BINARY_DIR}/inspect-v2-${suffix}.jsonl")
file(WRITE "${path}" "${start}\n")
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "${path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
string(REGEX MATCHALL "memory[.][a-z0-9_.]+ +0 +0 +0" rows "${report}")
list(LENGTH rows count)
if(NOT status EQUAL 0 OR NOT error STREQUAL "" OR NOT report MATCHES "Schema version: 2"
    OR NOT report MATCHES "Containers\n  None" OR NOT count EQUAL 37
    OR NOT report MATCHES "Warning: Incomplete: terminal session_end record is missing[.]\n$")
    message(FATAL_ERROR "Unexpected incomplete session report: ${error}\n${report}")
endif()

file(APPEND "${path}" "invalid\n")
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "${path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
file(REMOVE "${path}")
if(NOT status EQUAL 1 OR NOT report STREQUAL "" OR NOT error MATCHES "invalid_json")
    message(FATAL_ERROR "Malformed artifact produced unexpected output: ${error}\n${report}")
endif()

file(WRITE "${path}" [=[{"schema_version":3}]=])
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "${path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
file(REMOVE "${path}")
if(NOT status EQUAL 1 OR NOT report STREQUAL "" OR NOT error MATCHES "Supported schema_version values are 1 and 2")
    message(FATAL_ERROR "Unexpected unsupported-version diagnostic: ${error}")
endif()

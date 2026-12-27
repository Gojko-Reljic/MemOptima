if(NOT DEFINED MEMOPTIMA_EXECUTABLE)
    message(FATAL_ERROR "MEMOPTIMA_EXECUTABLE must be provided.")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef artifact_suffix)
set(artifact_path "${CMAKE_CURRENT_BINARY_DIR}/memoptima-forecast-${artifact_suffix}.jsonl")

file(WRITE "${artifact_path}"
"{\"record_type\":\"session_start\",\"schema_version\":1,\"application_version\":\"0.6.0\",\"started_at_utc\":\"2026-11-14T12:00:00.000Z\",\"requested_sample_count\":3,\"requested_interval_ms\":\"10000\",\"output_max_bytes\":\"536870912\",\"output_permissions_octal\":\"0600\",\"flush_after_each_record\":true,\"host_identifiers_included\":false}\n"
"{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":1,\"planned_offset_ms\":\"0\",\"captured_at_utc\":\"2026-11-14T12:00:00.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[]}\n"
"{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":2,\"planned_offset_ms\":\"10000\",\"captured_at_utc\":\"2026-11-14T12:00:10.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[]}\n"
"{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":3,\"planned_offset_ms\":\"20000\",\"captured_at_utc\":\"2026-11-14T12:00:20.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[]}\n"
"{\"record_type\":\"session_end\",\"schema_version\":1,\"outcome\":\"completed\",\"completed_sample_count\":3,\"ended_at_utc\":\"2026-11-14T12:00:20.001Z\",\"failure\":null}\n")

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast evidence "${artifact_path}"
    RESULT_VARIABLE forecast_result OUTPUT_VARIABLE forecast_output ERROR_VARIABLE forecast_error)
if(NOT forecast_result EQUAL 0 OR NOT forecast_error STREQUAL "")
    message(FATAL_ERROR "Forecast command failed: ${forecast_error}")
endif()
foreach(expected_text "Evidence forecast" "Samples: 3" "CONTAINER ID" "not an OOM event or memory leak")
    string(FIND "${forecast_output}" "${expected_text}" match_position)
    if(match_position EQUAL -1)
        message(FATAL_ERROR "Forecast output is missing: ${expected_text}")
    endif()
endforeach()

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast
    RESULT_VARIABLE usage_result OUTPUT_VARIABLE usage_output ERROR_VARIABLE usage_error)
if(NOT usage_result EQUAL 2 OR NOT usage_output STREQUAL "")
    message(FATAL_ERROR "Forecast usage error contract failed.")
endif()
string(FIND "${usage_error}" "'forecast' requires 'evidence <FILE> [--format json]' or 'evaluate <MANIFEST>'" usage_position)
if(usage_position EQUAL -1)
    message(FATAL_ERROR "Forecast usage error is unclear: ${usage_error}")
endif()

file(REMOVE "${artifact_path}")

# Compare both versions against the pre-opt-in v1 report, changing only the artifact path.
file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v1.txt" baseline)
foreach(version IN ITEMS 1 2)
    set(relative_path "tests/fixtures/forecast_v${version}.jsonl")
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast evidence "${relative_path}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
    string(REPLACE "Path: tests/fixtures/forecast_v1.jsonl" "Path: ${relative_path}" expected "${baseline}")
    if(NOT status EQUAL 0 OR NOT error STREQUAL "" OR NOT output STREQUAL expected)
        message(FATAL_ERROR "Unexpected version-${version} forecast: ${status} ${error}\n${output}")
    endif()
endforeach()

# Fail on a later record without printing the forecast already supported by the first three.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v2.jsonl" records)
list(GET records 0 start)
list(GET records 1 first)
list(GET records 2 second)
list(GET records 3 third)
string(JSON start SET "${start}" requested_sample_count 4)
string(JSON fourth SET "${third}" sample_sequence 4)
string(JSON fourth SET "${fourth}" captured_at_utc "\"2026-01-01T00:00:15.000Z\"")
string(JSON duplicate GET "${fourth}" containers 0)
string(JSON duplicate SET "${duplicate}" cgroup_path "\"/system.slice/docker-test.scope\"")
string(JSON duplicate SET "${duplicate}" memory current_bytes "\"301\"")
string(JSON fourth SET "${fourth}" containers 1 "${duplicate}")
string(REPLACE "\n" "" start "${start}")
string(REPLACE "\n" "" fourth "${fourth}")
file(WRITE "${artifact_path}" "${start}\n${first}\n${second}\n${third}\n${fourth}\n")
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast evidence "${artifact_path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
file(REMOVE "${artifact_path}")
set(expected_error "Error: unable to forecast evidence artifact: Line 5: a canonical container ID has conflicting memory observations in one sample.\n")
if(NOT status EQUAL 1 OR NOT output STREQUAL "" OR NOT error STREQUAL expected_error)
    message(FATAL_ERROR "Unexpected conflicting-ID result: ${status} ${error}\n${output}")
endif()

# A malformed optional signal still fails whole-record validation.
string(JSON bad SET "${third}" containers 0 memory psi some 0)
string(REPLACE "\n" "" bad "${bad}")
file(WRITE "${artifact_path}" "${start}\n${first}\n${second}\n${bad}\n")
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast evidence "${artifact_path}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
file(REMOVE "${artifact_path}")
if(NOT status EQUAL 1 OR NOT output STREQUAL "" OR NOT error MATCHES "Line 4 .*invalid_value")
    message(FATAL_ERROR "Malformed optional signal was not rejected: ${status} ${error}\n${output}")
endif()

# Compare raw bytes including member order, compact spelling and final LF.
set(directory "${CMAKE_CURRENT_BINARY_DIR}/forecast-json-${artifact_suffix}")
file(MAKE_DIRECTORY "${directory}")
function(check_report name)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_json_${name}.json" golden)
    string(REPLACE "0.14.0" "${MEMOPTIMA_VERSION}" golden "${golden}")
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast evidence f --format json
        WORKING_DIRECTORY "${directory}"
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT status EQUAL 0 OR NOT error STREQUAL "" OR NOT output STREQUAL golden)
        message(FATAL_ERROR "Unexpected ${name} JSON forecast: ${status} ${error}\n${output}")
    endif()
endfunction()
foreach(version IN ITEMS 1 2)
    file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v${version}.jsonl" records)
    list(JOIN records "\n" complete)
    file(WRITE "${directory}/f" "${complete}\n")
    check_report(available)
    list(GET records 2 middle)
    string(JSON middle SET "${middle}" containers "[]")
    string(REPLACE "\n" "" middle "${middle}")
    list(REMOVE_AT records 2)
    list(INSERT records 2 "${middle}")
    list(JOIN records "\n" discontinuous)
    file(WRITE "${directory}/f" "${discontinuous}\n")
    check_report(discontinuous)
endforeach()
file(REMOVE_RECURSE "${directory}")

foreach(tail IN ITEMS "--format" "--format;text" "--format=json" "--format;json;extra" "--format;JSON")
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" forecast evidence missing ${tail}
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT status EQUAL 2 OR NOT output STREQUAL "" OR NOT error STREQUAL usage_error)
        message(FATAL_ERROR "Unexpected forecast usage result for ${tail}: ${status} ${error}")
    endif()
endforeach()

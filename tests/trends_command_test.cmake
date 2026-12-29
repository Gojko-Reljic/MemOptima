cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED MEMOPTIMA_EXECUTABLE)
    message(FATAL_ERROR "MEMOPTIMA_EXECUTABLE must be provided.")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef artifact_suffix)
set(test_directory "${CMAKE_CURRENT_BINARY_DIR}/memoptima-trends-${artifact_suffix}")
file(MAKE_DIRECTORY "${test_directory}")
set(artifact_path "${test_directory}/evidence.jsonl")
set(manifest_path "${test_directory}/manifest.json")
set(invalid_manifest_path "${test_directory}/invalid-manifest.json")

file(WRITE "${artifact_path}"
"{\"record_type\":\"session_start\",\"schema_version\":1,\"application_version\":\"0.7.0\",\"started_at_utc\":\"2026-01-01T00:00:00.000Z\",\"requested_sample_count\":3,\"requested_interval_ms\":\"5000\",\"output_max_bytes\":\"536870912\",\"output_permissions_octal\":\"0600\",\"flush_after_each_record\":true,\"host_identifiers_included\":false}\n"
"{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":1,\"planned_offset_ms\":\"0\",\"captured_at_utc\":\"2026-01-01T00:00:00.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[]}\n"
"{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":2,\"planned_offset_ms\":\"5000\",\"captured_at_utc\":\"2026-01-01T00:00:05.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[]}\n"
"{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":3,\"planned_offset_ms\":\"10000\",\"captured_at_utc\":\"2026-01-01T00:00:10.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[]}\n"
"{\"record_type\":\"session_end\",\"schema_version\":1,\"outcome\":\"completed\",\"completed_sample_count\":3,\"ended_at_utc\":\"2026-01-01T00:00:10.001Z\",\"failure\":null}\n")
file(WRITE "${manifest_path}" "{\"manifest_version\":1,\"artifacts\":[{\"path\":\"evidence.jsonl\"}]}")
file(WRITE "${invalid_manifest_path}" "not JSON")

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${manifest_path}"
    RESULT_VARIABLE success_result OUTPUT_VARIABLE success_output ERROR_VARIABLE success_error)
if(NOT success_result EQUAL 0 OR NOT success_error STREQUAL "")
    message(FATAL_ERROR "Trends command failed: ${success_error}")
endif()
if(NOT success_output STREQUAL "No container observation epochs found in manifest.\n")
    message(FATAL_ERROR "Unexpected empty trends output: ${success_output}")
endif()

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${invalid_manifest_path}"
    RESULT_VARIABLE invalid_result OUTPUT_VARIABLE invalid_output ERROR_VARIABLE invalid_error)
if(NOT invalid_result EQUAL 1 OR NOT invalid_output STREQUAL "")
    message(FATAL_ERROR "Invalid trend manifest error contract failed.")
endif()
string(FIND "${invalid_error}" "Error: unable to load trend manifest:" invalid_position)
if(invalid_position EQUAL -1)
    message(FATAL_ERROR "Invalid trend manifest diagnostic is unclear: ${invalid_error}")
endif()

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze
    RESULT_VARIABLE usage_result OUTPUT_VARIABLE usage_output ERROR_VARIABLE usage_error)
if(NOT usage_result EQUAL 2 OR NOT usage_output STREQUAL "")
    message(FATAL_ERROR "Trends usage error contract failed.")
endif()
string(FIND "${usage_error}" "'trends' requires 'analyze <MANIFEST> [--signals]'" usage_position)
if(usage_position EQUAL -1)
    message(FATAL_ERROR "Trends usage error is unclear: ${usage_error}")
endif()

# Reverse the manifest order and vary only the schema of each session.
file(WRITE "${manifest_path}" [=[{"manifest_version":1,"artifacts":[{"path":"late.jsonl"},{"path":"evidence.jsonl"}]}]=])
foreach(version IN ITEMS 1 2)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v${version}.jsonl" session${version})
endforeach()
# Compare the entire report, including empty lines and the final LF.
function(check_signals fixture)
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze ${ARGN} --signals
        WORKING_DIRECTORY "${test_directory}"
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/trend_signals_${fixture}.txt" expected)
    if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR NOT report STREQUAL expected)
        message(FATAL_ERROR "Unexpected ${fixture} signal report: ${status} ${error} ${report}")
    endif()
endfunction()

file(WRITE "${test_directory}/late.jsonl"
    [=[{"record_type":"session_start","schema_version":2,"application_version":"0.12.0","started_at_utc":"2026-01-01T00:01:00.000Z","requested_sample_count":3,"requested_interval_ms":"5000","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false}
]=])
check_signals(empty manifest.json)

file(WRITE "${artifact_path}" "${session1}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/fixtures/trend_signals_late.jsonl" "${test_directory}/late.jsonl" COPYONLY)
check_signals(mixed manifest.json)
file(WRITE "${test_directory}/--signals" [=[{"manifest_version":1,"artifacts":[{"path":"evidence.jsonl"}]}]=])
check_signals(v1 --signals)
file(WRITE "${artifact_path}" "${session2}")
check_signals(v2 --signals)
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze --signals
    WORKING_DIRECTORY "${test_directory}"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/trend_signals_v2.txt" golden)
string(FIND "${golden}" "\nMemory trends\n${report}\nSignal details\n" table)
if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR table EQUAL -1)
    message(FATAL_ERROR "A sole --signals must remain a literal filename.")
endif()

# Complete the late session and vary only the final PSI totals. The previous
# sample has some=21 and full=9. Check each line independently over five seconds.
function(check_pressure some_delta some_result full_delta full_result)
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/trend_signals_late.jsonl" session)
    math(EXPR some_total "21 + ${some_delta}")
    math(EXPR full_total "9 + ${full_delta}")
    string(REPLACE [["total_microseconds":"22"]] "\"total_microseconds\":\"${some_total}\"" session "${session}")
    string(REPLACE [["total_microseconds":"8"]] "\"total_microseconds\":\"${full_total}\"" session "${session}")
    file(WRITE "${artifact_path}" "${session}"
        [=[{"record_type":"session_end","schema_version":2,"outcome":"completed","completed_sample_count":3,"ended_at_utc":"2026-01-01T00:01:10.000Z","failure":null}
]=])
    file(READ "${CMAKE_CURRENT_LIST_DIR}/fixtures/trend_signals_pressure.txt.in" golden)
    string(CONFIGURE "${golden}" expected @ONLY)
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze --signals --signals
        WORKING_DIRECTORY "${test_directory}"
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR NOT report STREQUAL expected)
        message(FATAL_ERROR "Unexpected PSI report for ${some_delta}/${full_delta}: ${status} ${error} ${report}")
    endif()
endfunction()

check_pressure(0 "0.00% status=available" 1 "0.00% status=available")
check_pressure(1 "0.00% status=available" 0 "0.00% status=available")
check_pressure(4999000 "99.98% status=available" 5001000 "N/A status=invalid_interval")
check_pressure(5001000 "N/A status=invalid_interval" 4999000 "99.98% status=available")
check_pressure(5000000 "100.00% status=available" 5000001 "N/A status=invalid_interval")
check_pressure(5000001 "N/A status=invalid_interval" 5000000 "100.00% status=available")

configure_file("${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v2_not_exposed.jsonl" "${artifact_path}" COPYONLY)
execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze --signals --signals
    WORKING_DIRECTORY "${test_directory}"
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
string(FIND "${report}" "psi_some delta_us=N/A stall=N/A status=not_exposed\n  n=0 first=N/A last=N/A elapsed_ms=0 break=not_exposed\n" missing)
if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR missing EQUAL -1)
    message(FATAL_ERROR "Missing PSI measurement lost its reason: ${error} ${report}")
endif()

foreach(suffix IN ITEMS "" " " "  ")
    string(REPLACE "/docker/test" "/docker/test${suffix}" spaced "${session2}")
    file(WRITE "${artifact_path}" "${spaced}")
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze --signals --signals
        WORKING_DIRECTORY "${test_directory}"
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    string(FIND "${report}" "\npath=/docker/test${suffix}\n" path_position)
    string(REPLACE "\npath=/docker/test${suffix}\n" "\n" rest "${report}")
    if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR path_position EQUAL -1 OR rest MATCHES " \n")
        message(FATAL_ERROR "Incorrect path or trailing whitespace: ${report} ${error}")
    endif()
endforeach()

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" --help OUTPUT_VARIABLE help)
function(check_invalid_trends)
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze ${ARGN}
        WORKING_DIRECTORY "${test_directory}"
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    if(NOT status STREQUAL "2" OR NOT report STREQUAL "" OR NOT error STREQUAL
        "Error: 'trends' requires 'analyze <MANIFEST> [--signals]'.\n\n${help}")
        message(FATAL_ERROR "Unexpected usage result for ${ARGN}: ${status} ${report} ${error}")
    endif()
endfunction()
check_invalid_trends(--signals manifest.json)
check_invalid_trends(missing --signals=true)
check_invalid_trends(missing --Signals)
check_invalid_trends(missing --signals --signals)
check_invalid_trends(missing --signals extra)
check_invalid_trends(-- manifest.json)

execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${invalid_manifest_path}" --signals
    RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
if(NOT status STREQUAL "1" OR NOT report STREQUAL "" OR NOT error STREQUAL invalid_error)
    message(FATAL_ERROR "Signal mode changed the manifest load diagnostic.")
endif()

# A second identity in the final sample needs an extended prefix in both sections.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v2.jsonl" records)
list(GET records 3 last_sample)
string(JSON original GET "${last_sample}" containers 0)
string(REPEAT "a" 12 prefix)
string(REPEAT "b" 52 suffix)
string(JSON other SET "${original}" container_id "\"${prefix}${suffix}\"")
foreach(kind IN ITEMS other original)
    string(JSON sample SET "${last_sample}" containers 1 "${${kind}}")
    string(REPLACE "\n" "" sample "${sample}")
    string(REPLACE "${last_sample}" "${sample}" input "${session2}")
    file(WRITE "${artifact_path}" "${input}")
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze --signals --signals
        WORKING_DIRECTORY "${test_directory}"
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    if(kind STREQUAL "other")
        foreach(id IN ITEMS "${prefix}a" "${prefix}b")
            string(FIND "${report}" "\n${id}  " table_id)
            string(FIND "${report}" " id=${id} epoch=1 " detail_id)
            if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR table_id EQUAL -1 OR detail_id EQUAL -1)
                message(FATAL_ERROR "Ambiguous signal identity: ${error} ${report}")
            endif()
        endforeach()
    else()
        # A duplicate passes catalog construction and fails during analyzer replay.
        if(NOT status STREQUAL "1" OR NOT report STREQUAL "" OR NOT error STREQUAL
            "Error: unable to analyze trend manifest: The container identity already has an observation in this sample.\n")
            message(FATAL_ERROR "Unexpected late failure: ${status} ${report} ${error}")
        endif()
    endif()
endforeach()

foreach(first IN ITEMS 1 2)
    file(WRITE "${artifact_path}" "${session${first}}")
    foreach(second IN ITEMS 1 2)
        string(REPLACE "T00:00:" "T00:01:" late "${session${second}}")
        file(WRITE "${test_directory}/late.jsonl" "${late}")
        execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${manifest_path}"
            RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
        if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR report STREQUAL "")
            message(FATAL_ERROR "Trend sessions ${first}/${second} failed: ${error}")
        endif()
        if(first EQUAL 1 AND second EQUAL 1)
            set(baseline "${report}")
        elseif(NOT report STREQUAL baseline)
            message(FATAL_ERROR "Trend report changed for ${first}/${second}: ${report}")
        endif()
    endforeach()
endforeach()

# Process a valid session before the invalid one. Neither failure may print an epoch.
file(WRITE "${manifest_path}" [=[{"manifest_version":1,"artifacts":[{"path":"evidence.jsonl"},{"path":"late.jsonl"}]}]=])
file(WRITE "${artifact_path}" "${session1}")
string(REPLACE [=["some":null]=] [=["some":0]=] invalid_optional "${late}")
string(REPLACE [=["record_type":"session_end","schema_version":2]=]
               [=["record_type":"session_end","schema_version":1]=] mixed "${late}")
set(invalid_optional_error "Line 2 .*invalid_value")
set(mixed_error "Line 5: schema version changed during the session")
foreach(invalid IN ITEMS invalid_optional mixed)
    file(WRITE "${test_directory}/late.jsonl" "${${invalid}}")
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${manifest_path}"
        RESULT_VARIABLE status OUTPUT_VARIABLE report ERROR_VARIABLE error)
    if(NOT status STREQUAL "1" OR NOT report STREQUAL "" OR NOT error MATCHES "${${invalid}_error}")
        message(FATAL_ERROR "Unexpected ${invalid} result: ${status} ${report} ${error}")
    endif()
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${manifest_path}" --signals
        RESULT_VARIABLE signal_status OUTPUT_VARIABLE signal_report ERROR_VARIABLE signal_error)
    if(NOT signal_status STREQUAL "1" OR NOT signal_report STREQUAL "" OR NOT signal_error STREQUAL error)
        message(FATAL_ERROR "Signal mode printed partial results or changed the analysis diagnostic.")
    endif()
endforeach()

file(REMOVE_RECURSE "${test_directory}")

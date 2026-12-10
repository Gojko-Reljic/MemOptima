if(NOT DEFINED MEMOPTIMA_EXECUTABLE)
    message(FATAL_ERROR "MEMOPTIMA_EXECUTABLE must be provided.")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef artifact_suffix)
set(test_directory "${CMAKE_CURRENT_BINARY_DIR}/memoptima-evidence-text-bounds-${artifact_suffix}")
file(MAKE_DIRECTORY "${test_directory}")
set(artifact_path "${test_directory}/oversized.jsonl")
set(manifest_path "${test_directory}/manifest.json")
string(REPEAT "x" 4097 oversized_path)

file(WRITE "${artifact_path}" "{\"record_type\":\"session_start\",\"schema_version\":1,\"application_version\":\"0.11.0\",\"started_at_utc\":\"2026-11-30T00:00:00.000Z\",\"requested_sample_count\":1,\"requested_interval_ms\":\"100\",\"output_max_bytes\":\"536870912\",\"output_permissions_octal\":\"0600\",\"flush_after_each_record\":true,\"host_identifiers_included\":false}\n")
file(APPEND "${artifact_path}" "{\"record_type\":\"sample\",\"schema_version\":1,\"sample_sequence\":1,\"planned_offset_ms\":\"0\",\"captured_at_utc\":\"2026-11-30T00:00:00.000Z\",\"schedule_delay_ms\":\"0\",\"skipped_container_count\":\"0\",\"discovery_warnings\":[],\"containers\":[{\"container_id\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\",\"cgroup_path\":\"${oversized_path}\",\"memory\":{},\"assessment\":{}}]}\n")
file(WRITE "${manifest_path}" "{\"manifest_version\":1,\"artifacts\":[{\"path\":\"oversized.jsonl\"}]}")

execute_process(
    COMMAND "${MEMOPTIMA_EXECUTABLE}" trends analyze "${manifest_path}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(result EQUAL 0)
    message(FATAL_ERROR "Trends analysis unexpectedly accepted an oversized cgroup path.")
endif()
if(NOT output STREQUAL "")
    message(FATAL_ERROR "Trends analysis emitted standard output on validation failure: ${output}")
endif()
string(FIND "${error}" "A decoded JSON string exceeds the configured limit." detail_position)
if(detail_position EQUAL -1)
    message(FATAL_ERROR "Trends analysis did not report the free-text bound: ${error}")
endif()

file(REMOVE_RECURSE "${test_directory}")

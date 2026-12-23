if(NOT DEFINED MEMOPTIMA_EXECUTABLE OR NOT DEFINED MEMOPTIMA_EXPECTED_VERSION)
    message(FATAL_ERROR "Provide MEMOPTIMA_EXECUTABLE and MEMOPTIMA_EXPECTED_VERSION.")
endif()

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef artifact_suffix)
set(artifact_path "${CMAKE_CURRENT_BINARY_DIR}/memoptima-sample-${artifact_suffix}.jsonl")

function(check_session_versions records expected_schema)
    list(LENGTH records record_count)
    if(NOT record_count EQUAL 3)
        message(FATAL_ERROR "Expected one complete sample session.")
    endif()
    set(expected_types session_start sample session_end)
    foreach(record IN LISTS records)
        list(POP_FRONT expected_types expected_type)
        string(JSON type GET "${record}" record_type)
        if(NOT type STREQUAL expected_type)
            message(FATAL_ERROR "Expected ${expected_type}, got ${type}.")
        endif()
        if(type STREQUAL "session_start")
            string(JSON version_text GET "${record}" application_version)
            if(NOT version_text STREQUAL MEMOPTIMA_EXPECTED_VERSION)
                message(FATAL_ERROR "Expected application ${MEMOPTIMA_EXPECTED_VERSION}, got ${version_text}.")
            endif()
        endif()
        string(JSON actual GET "${record}" schema_version)
        if(NOT actual EQUAL expected_schema)
            message(FATAL_ERROR "Expected schema ${expected_schema}, got ${actual}.")
        endif()
    endforeach()
endfunction()

function(assert_usage_error expected_error)
    execute_process(
        COMMAND "${MEMOPTIMA_EXECUTABLE}" sample containers ${ARGN}
        RESULT_VARIABLE command_result
        OUTPUT_VARIABLE command_output
        ERROR_VARIABLE command_error
    )

    if(NOT command_result EQUAL 2)
        message(FATAL_ERROR "Usage error returned exit code ${command_result}, expected 2.")
    endif()
    if(NOT command_output STREQUAL "")
        message(FATAL_ERROR "Usage error wrote to standard output: ${command_output}")
    endif()
    string(FIND "${command_error}" "${expected_error}" match_position)
    if(match_position EQUAL -1)
        message(FATAL_ERROR "Usage error output is missing: ${expected_error}")
    endif()
    if(EXISTS "${artifact_path}")
        message(FATAL_ERROR "Usage error unexpectedly created an artifact.")
    endif()
endfunction()

assert_usage_error("requires --count, --interval, and --output" --count 1 --interval 100ms)
assert_usage_error("invalid --count" --count 0 --interval 100ms --output "${artifact_path}")
assert_usage_error("invalid --interval" --count 1 --interval 99ms --output "${artifact_path}")
assert_usage_error("received unknown option '--unknown'" --count 1 --interval 100ms --unknown value)
assert_usage_error("received --count more than once" --count 1 --count 2 --output "${artifact_path}")

execute_process(
    COMMAND "${MEMOPTIMA_EXECUTABLE}" sample containers --output "${artifact_path}" --interval 100ms --count 1
    RESULT_VARIABLE command_result
    OUTPUT_VARIABLE command_output
    ERROR_VARIABLE command_error
)

if(NOT command_result EQUAL 0)
    message(FATAL_ERROR "Sampling command failed with exit code ${command_result}: ${command_error}")
endif()
if(NOT command_output STREQUAL "")
    message(FATAL_ERROR "Sampling command wrote to standard output: ${command_output}")
endif()
string(FIND "${command_error}" "Sampling session completed: 1 sample(s), artifact:" summary_position)
if(summary_position EQUAL -1)
    message(FATAL_ERROR "Sampling command summary is missing or unclear: ${command_error}")
endif()
if(NOT EXISTS "${artifact_path}")
    message(FATAL_ERROR "Sampling command did not create its artifact.")
endif()

file(STRINGS "${artifact_path}" records)
check_session_versions("${records}" 1)

execute_process(
    COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "${artifact_path}"
    RESULT_VARIABLE inspect_result
    OUTPUT_VARIABLE inspect_output
    ERROR_VARIABLE inspect_error
)
if(NOT inspect_result EQUAL 0 OR NOT inspect_error STREQUAL "")
    message(FATAL_ERROR "Evidence inspection failed: ${inspect_error}")
endif()
string(FIND "${inspect_output}" "Completed samples: 1" inspect_position)
if(inspect_position EQUAL -1)
    message(FATAL_ERROR "Evidence inspection output is missing its sample summary: ${inspect_output}")
endif()
# Use the recorded observation even if containers start or stop after sampling.
list(GET records 1 sample)
string(JSON container_count LENGTH "${sample}" containers)
if(container_count EQUAL 0)
    if(NOT inspect_output MATCHES "Containers\n  None\n" OR inspect_output MATCHES "legacy schema-v1 rules")
        message(FATAL_ERROR "Unexpected empty v1 container summary: ${inspect_output}")
    endif()
else()
    string(JSON first_id GET "${sample}" containers 0 container_id)
    string(SUBSTRING "${first_id}" 0 12 id_prefix)
    string(TOLOWER "${id_prefix}" id_prefix)
    # The event table repeats the IDs, so count only the container summary rows.
    string(FIND "${inspect_output}" "\nEvent observations during this session\n" events_position)
    if(events_position EQUAL -1)
        message(FATAL_ERROR "Missing event observations for a nonempty v1 sample.")
    endif()
    string(SUBSTRING "${inspect_output}" 0 ${events_position} summary)
    string(REGEX MATCHALL "\n[0-9a-f]+ +" rows "${summary}")
    list(LENGTH rows row_count)
    if(NOT summary MATCHES "Containers\nCONTAINER +CGROUP PATH"
        OR NOT row_count EQUAL container_count OR NOT summary MATCHES "\n${id_prefix}[0-9a-f]* +"
        OR NOT inspect_output MATCHES "legacy schema-v1 rules")
        message(FATAL_ERROR "Expected ${container_count} v1 container rows and a legacy assessment note: ${inspect_output}")
    endif()
endif()
string(FIND "${inspect_output}" "highest_risk=" inspect_legacy_field_position)
if(NOT inspect_legacy_field_position EQUAL -1)
    message(FATAL_ERROR "Evidence inspection output still exposes a legacy risk field: ${inspect_output}")
endif()

file(REMOVE "${artifact_path}")

set(required_options --count 1 --interval 100ms --output "${artifact_path}")
foreach(invalid IN ITEMS 0 3 02 v2)
    assert_usage_error("invalid --schema-version" ${required_options} --schema-version "${invalid}")
endforeach()
assert_usage_error("requires --count" ${required_options} --schema-version)
assert_usage_error("received --schema-version more than once" ${required_options}
    --schema-version 1 --schema-version 2)

foreach(version IN ITEMS 1 2)
    execute_process(
        COMMAND "${MEMOPTIMA_EXECUTABLE}" sample containers --schema-version "${version}" ${required_options}
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error
    )
    if(NOT status EQUAL 0 OR NOT output STREQUAL "" OR NOT error STREQUAL command_error)
        message(FATAL_ERROR "Unexpected sampling result for version ${version}: ${status} ${output} ${error}")
    endif()
    file(STRINGS "${artifact_path}" records)
    check_session_versions("${records}" "${version}")
    if(version EQUAL 2)
        list(GET records 1 sample)
        foreach(field IN ITEMS invalid_container_id_entry_count container_limit_omitted_entry_count)
            string(JSON field_type TYPE "${sample}" "${field}")
            if(NOT field_type STREQUAL "STRING")
                message(FATAL_ERROR "Expected decimal string for ${field}.")
            endif()
        endforeach()
        execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" inspect evidence "${artifact_path}"
            RESULT_VARIABLE inspect_status OUTPUT_VARIABLE report ERROR_VARIABLE inspect_error)
        if(NOT inspect_status EQUAL 0 OR NOT inspect_error STREQUAL ""
            OR NOT report MATCHES "Schema version: 2" OR NOT report MATCHES "Memory signal coverage"
            OR report MATCHES "legacy schema-v1 rules")
            message(FATAL_ERROR "Unexpected version-2 inspection output: ${report} ${inspect_error}")
        endif()
    endif()
    file(REMOVE "${artifact_path}")
endforeach()

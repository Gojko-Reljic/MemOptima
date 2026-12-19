string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef suffix)
set(directory "${CMAKE_CURRENT_BINARY_DIR}/v2-rejection-${suffix}")
file(MAKE_DIRECTORY "${directory}")
set(artifact "${directory}/evidence.jsonl")
set(manifest "${directory}/manifest.json")
file(WRITE "${manifest}" [=[{"manifest_version":1,"artifacts":[{"path":"evidence.jsonl"}]}]=])
file(WRITE "${artifact}" [=[{"record_type":"session_start","schema_version":2,"application_version":"0.12.0","started_at_utc":"2026-01-01T00:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"10000","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false}
{"record_type":"sample","schema_version":2,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-01-01T00:00:00.000Z","schedule_delay_ms":"0","invalid_container_id_entry_count":"0","container_limit_omitted_entry_count":"0","discovery_warnings":[],"containers":[]}
{"record_type":"session_end","schema_version":2,"outcome":"completed","completed_sample_count":1,"ended_at_utc":"2026-01-01T00:00:01.000Z","failure":null}
]=])

function(check_rejection prefix)
    execute_process(COMMAND "${MEMOPTIMA_EXECUTABLE}" ${ARGN}
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
    set(expected "Error: unable to ${prefix}: ")
    foreach(line RANGE 1 3)
        string(APPEND expected "Line ${line} at $.schema_version [unsupported_schema_version]: Only schema_version 1 is supported.")
        if(line LESS 3)
            string(APPEND expected "\\n")
        endif()
    endforeach()
    string(APPEND expected "\n")
    if(NOT status STREQUAL "1" OR NOT output STREQUAL "" OR NOT error STREQUAL expected)
        message(FATAL_ERROR "${ARGN} returned ${status} with stdout '${output}' and stderr '${error}'")
    endif()
endfunction()

check_rejection("evaluate forecast manifest" forecast evaluate "${manifest}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/fixtures/forecast_v1.jsonl" "${directory}/first.jsonl" COPYONLY)
file(WRITE "${manifest}" [=[{"manifest_version":1,"artifacts":[{"path":"first.jsonl"},{"path":"evidence.jsonl"}]}]=])
check_rejection("evaluate forecast manifest" forecast evaluate "${manifest}")
file(REMOVE_RECURSE "${directory}")

# Keep collection and analysis reusable; terminal-specific presentation belongs to cli_support.
add_library(memoptima_core STATIC
    application_info.cpp
    analysis/cgroup_memory_assessment.cpp
    analysis/memory_pressure.cpp
    analysis/memory_status.cpp
    container_observation_summary.cpp
    docker_container_memory_snapshot.cpp
    evidence_replay_metadata.cpp
    artifact/schema_v2_vocabulary.cpp
    evidence/artifact_catalog.cpp
    evidence/artifact_manifest.cpp
    evidence/schema_v2.cpp
    evidence_artifact_reader.cpp
    evidence_artifact_stream.cpp
    evidence_input_reader.cpp
    evidence_inspector.cpp
    evidence_record_parser.cpp
    evidence_record_v2.cpp
    strict_json_parser.cpp
    typed_evidence_artifact_reader.cpp
    forecast_evaluation/forecast_evaluation_analyzer.cpp
    forecast_evaluation/forecast_evaluation_service.cpp
    forecast/evidence_forecast.cpp
    forecast/memory_current_forecast.cpp
    forecast/memory_limit_forecast.cpp
    sampling/evidence_models.cpp
    sampling/jsonl_serializer.cpp
    sampling/jsonl_writer.cpp
    sampling/schema_v2_model.cpp
    sampling/schema_v2_serializer.cpp
    sampling/session_runner.cpp
    trends/trend_analysis_service.cpp
    trends/trend_analyzer.cpp
    trends/trend_signal_storage.cpp
    trends/trend_signal_input.cpp
    linux/cgroup_v2/cgroup_v2_capability_checker.cpp
    linux/cgroup_v2/cgroup_memory_parser.cpp
    linux/cgroup_v2/cgroup_memory_reader.cpp
    linux/cgroup_v2/cgroup_memory_v2_collection.cpp
    linux/cgroup_v2/schema_v2_cgroup_memory_collector.cpp
    linux/cgroup_v2/schema_v2_cgroup_memory_parser.cpp
    linux/cgroup_v2/docker_container_scanner.cpp
    linux/cgroup_v2/mountinfo_parser.cpp
    linux/cgroup_v2/psi_parser.cpp
    linux/meminfo_parser.cpp
    linux/memory_reader.cpp
    linux/process_ranker.cpp
    linux/process_scanner.cpp
    linux/process_status_parser.cpp
    memory_snapshot.cpp
    process_memory_info.cpp
    sampling/sampling_configuration.cpp
    utc_timestamp.cpp
    utc_timestamp_parser.cpp
)

target_include_directories(memoptima_core
    PUBLIC
        "${PROJECT_SOURCE_DIR}/include"
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
        "${PROJECT_BINARY_DIR}/generated/include"
)

target_link_libraries(memoptima_core
    PRIVATE
        memoptima_build_options
        nlohmann_json::nlohmann_json
)

set_target_properties(memoptima_core PROPERTIES
    CXX_EXTENSIONS OFF
)

add_library(memoptima_cli_support STATIC
    cli/container_observations_formatter.cpp
    cli/containers_formatter.cpp
    cli/evidence_forecast_json.cpp
    cli/evidence_inspection_formatter.cpp
    cli/evidence_inspection_json.cpp
    cli/forecast_evaluation_formatter.cpp
    cli/forecast_formatter.cpp
    cli/formatting.cpp
    cli/json_writer.cpp
    cli/monitor_runner.cpp
    cli/processes_formatter.cpp
    cli/status_formatter.cpp
    cli/trends_formatter.cpp
)

target_include_directories(memoptima_cli_support
    PRIVATE
        "${PROJECT_SOURCE_DIR}/include"
        "${PROJECT_SOURCE_DIR}/src"
)

target_link_libraries(memoptima_cli_support
    PRIVATE
        memoptima_build_options
        memoptima_core
)

set_target_properties(memoptima_cli_support PROPERTIES
    CXX_EXTENSIONS OFF
)

add_executable(memoptima
    cli/application_runner.cpp
    main.cpp
)

target_link_libraries(memoptima
    PRIVATE
        memoptima_build_options
        memoptima_core
        memoptima_cli_support
)

set_target_properties(memoptima PROPERTIES
    CXX_EXTENSIONS OFF
)

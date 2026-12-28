set(MEMOPTIMA_UNICODE_DATA_FILE
    "${PROJECT_SOURCE_DIR}/tests/data/unicode/16.0.0/UnicodeData.txt")
set(MEMOPTIMA_UNICODE_POLICY_HEADER
    "${PROJECT_BINARY_DIR}/generated/tests/test_unicode_terminal_policy.hpp")
add_custom_command(
    OUTPUT "${MEMOPTIMA_UNICODE_POLICY_HEADER}"
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_UNICODE_DATA=${MEMOPTIMA_UNICODE_DATA_FILE}"
        "-DMEMOPTIMA_UNICODE_POLICY_HEADER=${MEMOPTIMA_UNICODE_POLICY_HEADER}"
        "-DMEMOPTIMA_UNICODE_DATA_SHA256=ff58e5823bd095166564a006e47d111130813dcf8bf234ef79fa51a870edb48f"
        -P "${PROJECT_SOURCE_DIR}/cmake/generate_unicode_terminal_policy.cmake"
    DEPENDS
        "${MEMOPTIMA_UNICODE_DATA_FILE}"
        "${PROJECT_SOURCE_DIR}/cmake/generate_unicode_terminal_policy.cmake"
    COMMENT "Generating independent Unicode terminal policy data"
    VERBATIM
)
add_custom_target(memoptima_unicode_terminal_policy_data
    DEPENDS "${MEMOPTIMA_UNICODE_POLICY_HEADER}"
)

add_executable(memoptima_core_tests
    ../src/cli/application_runner.cpp
    application_info_test.cpp
    analysis/cgroup_memory_assessment_test.cpp
    analysis/memory_pressure_test.cpp
    analysis/memory_status_test.cpp
    cli/application_runner_test.cpp
    cgroup_memory_snapshot_test.cpp
    cli/container_observations_formatter_test.cpp
    container_observation_summary_test.cpp
    evidence/container_identity_test.cpp
    evidence/artifact_catalog_test.cpp
    evidence/artifact_manifest_test.cpp
    evidence/replay_metadata_test.cpp
    artifact/schema_v2_vocabulary_test.cpp
    evidence/schema_v2_test.cpp
    docker_container_memory_snapshot_test.cpp
    evidence_artifact_path_test.cpp
    evidence_artifact_stream_test.cpp
    evidence_input_reader_test.cpp
    evidence_inspector_test.cpp
    evidence_record_parser_test.cpp
    strict_json_parser_test.cpp
    forecast/evidence_forecast_test.cpp
    forecast/memory_current_forecast_test.cpp
    forecast_evaluation/forecast_evaluation_analyzer_test.cpp
    forecast_evaluation/forecast_evaluation_service_test.cpp
    forecast/memory_limit_forecast_test.cpp
    cli/containers_formatter_test.cpp
    cli/evidence_inspection_formatter_test.cpp
    cli/evidence_inspection_json_test.cpp
    cli/forecast_evaluation_formatter_test.cpp
    cli/evidence_forecast_json_test.cpp
    cli/forecast_formatter_test.cpp
    cli/formatting_test.cpp
    cli/monitor_runner_test.cpp
    cli/processes_formatter_test.cpp
    cli/status_formatter_test.cpp
    cli/json_writer_test.cpp
    cli/trends_formatter_test.cpp
    linux/cgroup_v2/mountinfo_parser_test.cpp
    linux/cgroup_v2/cgroup_memory_parser_test.cpp
    linux/cgroup_v2/cgroup_memory_reader_test.cpp
    linux/cgroup_v2/cgroup_memory_v2_collection_test.cpp
    linux/cgroup_v2/schema_v2_cgroup_memory_collector_test.cpp
    linux/cgroup_v2/schema_v2_cgroup_memory_parser_test.cpp
    linux/cgroup_v2/docker_container_scanner_test.cpp
    linux/cgroup_v2/psi_parser_test.cpp
    linux/process_ranker_test.cpp
    linux/process_status_parser_test.cpp
    memory_snapshot_test.cpp
    linux/meminfo_parser_test.cpp
    process_memory_info_test.cpp
    sampling/evidence_models_test.cpp
    sampling/jsonl_serializer_test.cpp
    sampling/jsonl_writer_test.cpp
    sampling/sampling_configuration_test.cpp
    sampling/schema_v2_model_test.cpp
    sampling/schema_v2_serializer_test.cpp
    sampling/session_runner_test.cpp
    trends/trend_analysis_service_test.cpp
    trends/trend_analyzer_test.cpp
    trends/trend_signal_analysis_test.cpp
    trends/trend_signal_counters_test.cpp
    trends/trend_signal_gauges_test.cpp
    utc_timestamp_test.cpp
    utc_timestamp_parser_test.cpp
    unicode_terminal_policy_test.cpp
)

set_source_files_properties(forecast_evaluation/forecast_evaluation_service_test.cpp PROPERTIES
    COMPILE_DEFINITIONS "MEMOPTIMA_EVALUATION_FIXTURES=\"${CMAKE_CURRENT_BINARY_DIR}\""
)
include(evaluation_fixtures.cmake)

set_source_files_properties(forecast/evidence_forecast_test.cpp trends/trend_analysis_service_test.cpp PROPERTIES
    COMPILE_DEFINITIONS "MEMOPTIMA_FORECAST_FIXTURES=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures\""
)

configure_file(fixtures/schema_v2.jsonl schema_v2.jsonl COPYONLY)
target_compile_definitions(memoptima_core_tests PRIVATE
    MEMOPTIMA_V2_FIXTURE="${CMAKE_CURRENT_BINARY_DIR}/schema_v2.jsonl"
)

add_dependencies(memoptima_core_tests memoptima_unicode_terminal_policy_data)

add_executable(memoptima_evidence_record_resource_benchmark
    sampling/evidence_record_resource_benchmark.cpp
)
target_link_libraries(memoptima_evidence_record_resource_benchmark
    PRIVATE
        memoptima_build_options
        memoptima_core
)
target_include_directories(memoptima_evidence_record_resource_benchmark
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
)
set_target_properties(memoptima_evidence_record_resource_benchmark PROPERTIES
    CXX_EXTENSIONS OFF
)

add_executable(memoptima_schema_v2_record_resource_benchmark
    sampling/schema_v2_record_resource_benchmark.cpp
)
target_link_libraries(memoptima_schema_v2_record_resource_benchmark
    PRIVATE
        memoptima_build_options
        memoptima_core
        nlohmann_json::nlohmann_json
)
target_include_directories(memoptima_schema_v2_record_resource_benchmark
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
)
set_target_properties(memoptima_schema_v2_record_resource_benchmark PROPERTIES
    CXX_EXTENSIONS OFF
)

add_executable(memoptima_forecast_evaluation_resource_benchmark
    forecast_evaluation/forecast_evaluation_resource_benchmark.cpp
)
target_link_libraries(memoptima_forecast_evaluation_resource_benchmark
    PRIVATE
        memoptima_build_options
        memoptima_core
)
set_target_properties(memoptima_forecast_evaluation_resource_benchmark PROPERTIES
    CXX_EXTENSIONS OFF
)

target_include_directories(memoptima_core_tests
    PRIVATE
        "${PROJECT_SOURCE_DIR}/src"
        "${PROJECT_BINARY_DIR}/generated/tests"
)

target_link_libraries(memoptima_core_tests
    PRIVATE
        memoptima_build_options
        memoptima_core
        memoptima_cli_support
        GTest::gtest_main
        nlohmann_json::nlohmann_json
)

set_target_properties(memoptima_core_tests PROPERTIES
    CXX_EXTENSIONS OFF
)

add_subdirectory(fuzz)

include(GoogleTest)
gtest_discover_tests(memoptima_core_tests DISCOVERY_MODE PRE_TEST)
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/test_labels.cmake")

find_program(MEMOPTIMA_TIMEOUT_EXECUTABLE timeout REQUIRED)

add_test(
    NAME MemOptimaCli.Help
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/help_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Version
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        "-DMEMOPTIMA_EXPECTED_VERSION=${PROJECT_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/tests/version_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.UsageErrors
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/usage_errors_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Status
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/status_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Processes
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/processes_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Containers
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/containers_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Assess
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/assess_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Monitor
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        "-DMEMOPTIMA_TIMEOUT_EXECUTABLE=${MEMOPTIMA_TIMEOUT_EXECUTABLE}"
        -P "${PROJECT_SOURCE_DIR}/tests/monitor_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Sample
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        "-DMEMOPTIMA_EXPECTED_VERSION=${PROJECT_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/tests/sample_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Forecast
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        "-DMEMOPTIMA_VERSION=${PROJECT_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/tests/forecast_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.ForecastEvaluation
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/forecast_evaluation_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.Trends
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/trends_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.TerminalEscaping
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/terminal_escape_command_test.cmake"
)

add_test(
    NAME MemOptimaCli.EvidenceTextBounds
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/evidence_text_bounds_command_test.cmake"
)

add_test(
    NAME MemOptimaInstall
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_BUILD_DIRECTORY=${PROJECT_BINARY_DIR}"
        "-DMEMOPTIMA_INSTALL_DIRECTORY=${PROJECT_BINARY_DIR}/install-test"
        "-DMEMOPTIMA_INSTALL_BINDIR=${CMAKE_INSTALL_BINDIR}"
        "-DMEMOPTIMA_INSTALL_DOCDIR=${CMAKE_INSTALL_DOCDIR}"
        "-DMEMOPTIMA_EXPECTED_VERSION=${PROJECT_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/tests/install_test.cmake"
)

add_test(
    NAME MemOptimaCli.ForecastEvaluationVersions
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        -P "${PROJECT_SOURCE_DIR}/tests/forecast_evaluation_versions_test.cmake"
)

add_test(
    NAME MemOptimaCli.InspectVersions
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        "-DMEMOPTIMA_VERSION=${PROJECT_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/tests/inspect_versions_command_test.cmake"
)

memoptima_label_directory_tests()

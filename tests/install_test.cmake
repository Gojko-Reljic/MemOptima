if(NOT DEFINED MEMOPTIMA_BUILD_DIRECTORY)
    message(FATAL_ERROR "MEMOPTIMA_BUILD_DIRECTORY must be provided.")
endif()

if(NOT DEFINED MEMOPTIMA_INSTALL_DIRECTORY)
    message(FATAL_ERROR "MEMOPTIMA_INSTALL_DIRECTORY must be provided.")
endif()

if(NOT DEFINED MEMOPTIMA_INSTALL_BINDIR)
    message(FATAL_ERROR "MEMOPTIMA_INSTALL_BINDIR must be provided.")
endif()

if(NOT DEFINED MEMOPTIMA_INSTALL_DOCDIR)
    message(FATAL_ERROR "MEMOPTIMA_INSTALL_DOCDIR must be provided.")
endif()

if(NOT DEFINED MEMOPTIMA_EXPECTED_VERSION)
    message(FATAL_ERROR "MEMOPTIMA_EXPECTED_VERSION must be provided.")
endif()

# This controlled path is always <build>/install-test, so each test run starts with a clean prefix.
file(REMOVE_RECURSE "${MEMOPTIMA_INSTALL_DIRECTORY}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${MEMOPTIMA_BUILD_DIRECTORY}" --prefix "${MEMOPTIMA_INSTALL_DIRECTORY}"
    RESULT_VARIABLE install_result
    OUTPUT_VARIABLE install_output
    ERROR_VARIABLE install_error
)

if(NOT install_result EQUAL 0)
    message(FATAL_ERROR "MemOptima installation failed with exit code ${install_result}: ${install_error}")
endif()

set(installed_executable "${MEMOPTIMA_INSTALL_DIRECTORY}/${MEMOPTIMA_INSTALL_BINDIR}/memoptima")
set(installed_document_directory "${MEMOPTIMA_INSTALL_DIRECTORY}/${MEMOPTIMA_INSTALL_DOCDIR}")

foreach(report IN ITEMS evidence_forecast evidence_inspection)
    set(schema "schemas/reports/${report}/v1.schema.json")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E compare_files
            "${CMAKE_CURRENT_LIST_DIR}/../docs/${schema}" "${installed_document_directory}/${schema}"
        COMMAND_ERROR_IS_FATAL ANY
    )
endforeach()

foreach(required_file
    "${installed_executable}"
    "${installed_document_directory}/LICENSE"
    "${installed_document_directory}/README.md"
    "${installed_document_directory}/DECISIONS.md"
    "${installed_document_directory}/0.12.0-scope.md"
    "${installed_document_directory}/releases/0.12.0-release-notes.md"
    "${installed_document_directory}/0.12.1-scope.md"
    "${installed_document_directory}/releases/0.12.1-release-notes.md"
    "${installed_document_directory}/0.13.0-scope.md"
    "${installed_document_directory}/releases/0.13.0-release-notes.md"
    "${installed_document_directory}/fixtures/schema_v2.jsonl"
    "${installed_document_directory}/fixtures/inspect_v2.txt"
    "${installed_document_directory}/user-guide.md"
    "${installed_document_directory}/metrics-and-pressure.md"
    "${installed_document_directory}/mvp-scope.md"
    "${installed_document_directory}/0.2.0-scope.md"
    "${installed_document_directory}/0.3.0-scope.md"
    "${installed_document_directory}/0.4.0-scope.md"
    "${installed_document_directory}/0.5.0-scope.md"
    "${installed_document_directory}/0.6.0-scope.md"
    "${installed_document_directory}/0.7.0-scope.md"
    "${installed_document_directory}/0.8.0-scope.md"
    "${installed_document_directory}/evidence-artifact-format.md"
    "${installed_document_directory}/trend-manifest-format.md"
    "${installed_document_directory}/trend-report-format.md"
    "${installed_document_directory}/forecast-evaluation-report-format.md")
    if(NOT EXISTS "${required_file}")
        message(FATAL_ERROR "Expected installed file is missing: ${required_file}")
    endif()
endforeach()

# Check inline Markdown file destinations in the installed layout. URL fragments
# identify sections within files and are outside this file-existence check.
file(GLOB_RECURSE installed_guides "${installed_document_directory}/*.md")
foreach(guide IN LISTS installed_guides)
    get_filename_component(directory "${guide}" DIRECTORY)
    file(READ "${guide}" markdown)
    string(REGEX MATCHALL "\\[[^]\n]*\\]\\([^)\n]+\\)" links "${markdown}")
    foreach(link IN LISTS links)
        string(REGEX REPLACE "^\\[[^]]*\\]\\(|\\)$" "" target "${link}")
        if(target MATCHES "^([A-Za-z][A-Za-z0-9+.-]*:|//|#)")
            continue()
        endif()
        string(REGEX REPLACE "[#?].*$" "" target "${target}")
        get_filename_component(destination "${target}" ABSOLUTE BASE_DIR "${directory}")
        file(RELATIVE_PATH relative "${installed_document_directory}" "${destination}")
        if(IS_ABSOLUTE "${target}" OR relative MATCHES "^\\.\\.(/|$)" OR NOT EXISTS "${destination}")
            message(FATAL_ERROR "Broken installed documentation link in ${guide}: ${target}")
        endif()
    endforeach()
endforeach()

execute_process(
    COMMAND "${installed_executable}" --version
    RESULT_VARIABLE version_result
    OUTPUT_VARIABLE version_output
    ERROR_VARIABLE version_error
)

if(NOT version_result EQUAL 0)
    message(FATAL_ERROR "Installed memoptima --version failed with exit code ${version_result}: ${version_error}")
endif()

if(NOT version_error STREQUAL "")
    message(FATAL_ERROR "Installed memoptima --version wrote to standard error: ${version_error}")
endif()

set(expected_version_output "memoptima ${MEMOPTIMA_EXPECTED_VERSION}\n")
if(NOT version_output STREQUAL expected_version_output)
    message(FATAL_ERROR "Unexpected installed version output: ${version_output}")
endif()

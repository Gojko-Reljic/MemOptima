cmake_minimum_required(VERSION 3.20)

project(MemOptima VERSION 0.13.0 LANGUAGES CXX)

include(CTest)
include(FetchContent)
include(GNUInstallDirs)

set(MEMOPTIMA_DOCKER_TEST_IMAGE "alpine:3.24.4" CACHE STRING
    "Docker image used by the explicitly invoked MemOptima integration check.")
find_program(MEMOPTIMA_DOCKER_EXECUTABLE NAMES docker)

option(MEMOPTIMA_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer." OFF)
option(MEMOPTIMA_ENABLE_GLIBCXX_ASSERTIONS
    "Enable libstdc++ runtime assertions for Debug and CI builds." OFF)
option(MEMOPTIMA_ENABLE_CLANG_TIDY
    "Enable the opt-in clang-tidy static-analysis target." OFF)
option(MEMOPTIMA_BUILD_FUZZERS "Build opt-in Clang libFuzzer targets." OFF)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(FATAL_ERROR "MemOptima currently supports GCC and Clang only.")
endif()

if(MEMOPTIMA_BUILD_FUZZERS)
    if(NOT BUILD_TESTING)
        message(FATAL_ERROR "MEMOPTIMA_BUILD_FUZZERS requires BUILD_TESTING=ON.")
    endif()
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "MEMOPTIMA_BUILD_FUZZERS requires the Clang C++ compiler.")
    endif()

    include(CheckCXXCompilerFlag)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-std=c++23")
    check_cxx_source_compiles(
        "#include <expected>
         int main() { std::expected<int, int> value{1}; return *value; }"
        MEMOPTIMA_FUZZER_STD_EXPECTED_SUPPORTED)
    unset(CMAKE_REQUIRED_FLAGS)
    if(NOT MEMOPTIMA_FUZZER_STD_EXPECTED_SUPPORTED)
        message(FATAL_ERROR
            "MEMOPTIMA_BUILD_FUZZERS requires C++23 std::expected from the selected Clang and standard library.")
    endif()
    set(MEMOPTIMA_PREVIOUS_TRY_COMPILE_TARGET_TYPE "${CMAKE_TRY_COMPILE_TARGET_TYPE}")
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    check_cxx_compiler_flag("-fsanitize=fuzzer-no-link,address,undefined"
        MEMOPTIMA_FUZZER_COMPILE_FLAGS_SUPPORTED)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE "${MEMOPTIMA_PREVIOUS_TRY_COMPILE_TARGET_TYPE}")
    unset(MEMOPTIMA_PREVIOUS_TRY_COMPILE_TARGET_TYPE)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer,address,undefined")
    check_cxx_source_compiles(
        "#include <cstddef>
         #include <cstdint>
         extern \"C\" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t) { return 0; }"
        MEMOPTIMA_FUZZER_LINK_FLAGS_SUPPORTED)
    unset(CMAKE_REQUIRED_FLAGS)
    if(NOT MEMOPTIMA_FUZZER_COMPILE_FLAGS_SUPPORTED OR
       NOT MEMOPTIMA_FUZZER_LINK_FLAGS_SUPPORTED)
        message(FATAL_ERROR "The selected Clang compiler does not support the required libFuzzer flags.")
    endif()
endif()

# Centralize the language standard and strict warnings so every project target uses the same policy.
add_library(memoptima_build_options INTERFACE)

target_compile_features(memoptima_build_options INTERFACE cxx_std_23)
target_compile_options(memoptima_build_options INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

# libstdc++ assertions catch invalid standard-library preconditions that sanitizers can miss,
# such as indexing within a vector's allocated capacity but beyond its logical size.
if(MEMOPTIMA_ENABLE_GLIBCXX_ASSERTIONS)
    target_compile_definitions(memoptima_build_options INTERFACE _GLIBCXX_ASSERTIONS)
endif()

# Sanitizers are opt-in so Release builds remain suitable for normal distribution and Valgrind.
if(MEMOPTIMA_ENABLE_SANITIZERS)
    target_compile_options(memoptima_build_options INTERFACE
        -fsanitize=address,undefined
        -fno-omit-frame-pointer
    )
    target_link_options(memoptima_build_options INTERFACE
        -fsanitize=address,undefined
    )
endif()

# The project version is the single source of truth; this header is generated in the build tree.
configure_file(
    cmake/version.hpp.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/include/memoptima/version.hpp"
    @ONLY
)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
# Keep nlohmann/json's interface definition consistent for every target that links it.
set(JSON_ImplicitConversions OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

add_subdirectory(src)

# Docker is used only by this explicitly invoked integration target, never by the MemOptima binary.
add_custom_target(memoptima_docker_integration
    COMMAND "${CMAKE_COMMAND}"
        "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
        "-DMEMOPTIMA_DOCKER_EXECUTABLE=${MEMOPTIMA_DOCKER_EXECUTABLE}"
        "-DMEMOPTIMA_DOCKER_TEST_IMAGE=${MEMOPTIMA_DOCKER_TEST_IMAGE}"
        -P "${PROJECT_SOURCE_DIR}/tests/docker_integration_check.cmake"
    COMMENT "Running the opt-in Docker cgroup v2 integration check"
    DEPENDS memoptima
    USES_TERMINAL
    VERBATIM
)

# Formatting is a development quality check, not a dependency of builds that explicitly disable tests.
if(BUILD_TESTING)
    find_program(MEMOPTIMA_CLANG_FORMAT_EXECUTABLE NAMES clang-format REQUIRED)

    file(GLOB_RECURSE MEMOPTIMA_FORMAT_SOURCES CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/include/*.hpp"
        "${PROJECT_SOURCE_DIR}/src/*.cpp"
        "${PROJECT_SOURCE_DIR}/src/*.hpp"
        "${PROJECT_SOURCE_DIR}/tests/*.cpp"
        "${PROJECT_SOURCE_DIR}/tests/*.hpp"
    )

    add_custom_target(memoptima_format_check
        COMMAND "${MEMOPTIMA_CLANG_FORMAT_EXECUTABLE}" --dry-run --Werror ${MEMOPTIMA_FORMAT_SOURCES}
        COMMENT "Checking C++ formatting with clang-format"
        VERBATIM
    )

    add_custom_target(memoptima_format
        COMMAND "${MEMOPTIMA_CLANG_FORMAT_EXECUTABLE}" -i ${MEMOPTIMA_FORMAT_SOURCES}
        COMMENT "Formatting C++ sources with clang-format"
        VERBATIM
    )

    if(MEMOPTIMA_ENABLE_CLANG_TIDY)
        find_program(MEMOPTIMA_CLANG_TIDY_EXECUTABLE NAMES clang-tidy REQUIRED)

        # Analyze translation units rather than headers directly. Included project headers are still
        # checked in their compiling context, while standalone header diagnostics stay meaningful.
        file(GLOB_RECURSE MEMOPTIMA_CLANG_TIDY_PRODUCTION_SOURCES CONFIGURE_DEPENDS
            "${PROJECT_SOURCE_DIR}/src/*.cpp"
        )
        file(GLOB_RECURSE MEMOPTIMA_CLANG_TIDY_TEST_SOURCES CONFIGURE_DEPENDS
            "${PROJECT_SOURCE_DIR}/tests/*.cpp"
        )
        # libFuzzer entry points are built only by the fuzz preset and are absent from this
        # compilation database. Corpus runners and invariants remain in the regular test build.
        list(FILTER MEMOPTIMA_CLANG_TIDY_TEST_SOURCES EXCLUDE REGEX
             ".*/tests/fuzz/[^/]*_fuzz\\.cpp$")
        set(MEMOPTIMA_CLANG_TIDY_SOURCES
            ${MEMOPTIMA_CLANG_TIDY_PRODUCTION_SOURCES}
            ${MEMOPTIMA_CLANG_TIDY_TEST_SOURCES}
        )
        add_custom_target(memoptima_clang_tidy_check
            COMMAND "${MEMOPTIMA_CLANG_TIDY_EXECUTABLE}"
                -p "${PROJECT_BINARY_DIR}"
                ${MEMOPTIMA_CLANG_TIDY_SOURCES}
            COMMENT "Running clang-tidy static analysis"
            VERBATIM
        )

        add_custom_target(memoptima_clang_tidy_required_full_checks
            COMMAND "${MEMOPTIMA_CLANG_TIDY_EXECUTABLE}"
                -p "${PROJECT_BINARY_DIR}"
                --warnings-as-errors=*
                ${MEMOPTIMA_CLANG_TIDY_SOURCES}
            COMMENT "Running required full clang-tidy checks for production and test code"
            VERBATIM
        )
    endif()
endif()

# GNUInstallDirs keeps the executable and documentation in standard, prefix-configurable locations.
install(
    TARGETS memoptima
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

# Keep the installed guides side by side while preserving links in the source tree.
function(memoptima_install_guide source)
    set(path "${PROJECT_SOURCE_DIR}/${source}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
    file(READ "${path}" content)
    string(REPLACE "](docs/" "](" content "${content}")
    string(REPLACE "](../tests/fixtures/" "](fixtures/" content "${content}")
    string(REPLACE "](../DECISIONS.md" "](DECISIONS.md" content "${content}")
    get_filename_component(name "${source}" NAME)
    set(output "${PROJECT_BINARY_DIR}/install-docs/${name}")
    file(WRITE "${output}" "${content}")
    install(FILES "${output}" DESTINATION "${CMAKE_INSTALL_DOCDIR}")
endfunction()

foreach(report IN ITEMS evidence_forecast evidence_inspection)
    install(
        FILES "${PROJECT_SOURCE_DIR}/docs/schemas/reports/${report}/v1.schema.json"
        DESTINATION "${CMAKE_INSTALL_DOCDIR}/schemas/reports/${report}"
    )
endforeach()

memoptima_install_guide(README.md)
memoptima_install_guide(docs/user-guide.md)
memoptima_install_guide(docs/evidence-artifact-format.md)

install(
    FILES
        "${PROJECT_SOURCE_DIR}/docs/releases/0.12.0-release-notes.md"
        "${PROJECT_SOURCE_DIR}/docs/releases/0.12.1-release-notes.md"
        "${PROJECT_SOURCE_DIR}/docs/releases/0.13.0-release-notes.md"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/releases"
)

install(
    FILES
        "${PROJECT_SOURCE_DIR}/tests/fixtures/inspect_v2.txt"
        "${PROJECT_SOURCE_DIR}/tests/fixtures/schema_v2.jsonl"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}/fixtures"
)

install(
    FILES
        "${PROJECT_SOURCE_DIR}/LICENSE"
        "${PROJECT_SOURCE_DIR}/DECISIONS.md"
        "${PROJECT_SOURCE_DIR}/docs/metrics-and-pressure.md"
        "${PROJECT_SOURCE_DIR}/docs/mvp-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.2.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.3.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.4.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.5.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.6.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.7.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.8.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.9.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.9.1-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.10.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.10.1-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.11.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.11.1-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.12.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.12.1-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/0.13.0-scope.md"
        "${PROJECT_SOURCE_DIR}/docs/trend-manifest-format.md"
        "${PROJECT_SOURCE_DIR}/docs/trend-report-format.md"
        "${PROJECT_SOURCE_DIR}/docs/forecast-evaluation-report-format.md"
        "${PROJECT_SOURCE_DIR}/docs/fuzzing.md"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
)

if(BUILD_TESTING)
# Pin GoogleTest to a commit so test builds remain reproducible over time.
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG 063de7e9578f82b369302001269680b4b1553359
    )
    FetchContent_MakeAvailable(googletest)

    include(tests/test_labels.cmake)
    add_subdirectory(tests)

    if(TARGET memoptima_clang_tidy_check)
        add_dependencies(memoptima_clang_tidy_check memoptima_unicode_terminal_policy_data)
        add_dependencies(memoptima_clang_tidy_required_full_checks memoptima_unicode_terminal_policy_data)
    endif()

    add_test(
        NAME MemOptimaFormat
        COMMAND "${CMAKE_COMMAND}" --build "${PROJECT_BINARY_DIR}" --target memoptima_format_check
    )
    memoptima_label_directory_tests()
endif()

# Run Valgrind only for Release: Debug already uses sanitizers, and combining both is not useful.
if(BUILD_TESTING AND CMAKE_BUILD_TYPE STREQUAL "Release")
    find_program(MEMOPTIMA_VALGRIND_EXECUTABLE NAMES valgrind REQUIRED)
    find_program(MEMOPTIMA_TIMEOUT_EXECUTABLE NAMES timeout REQUIRED)

    add_custom_target(memoptima_valgrind
        COMMAND "${CMAKE_COMMAND}"
            "-DMEMOPTIMA_EXECUTABLE=$<TARGET_FILE:memoptima>"
            "-DMEMOPTIMA_VALGRIND_EXECUTABLE=${MEMOPTIMA_VALGRIND_EXECUTABLE}"
            "-DMEMOPTIMA_TIMEOUT_EXECUTABLE=${MEMOPTIMA_TIMEOUT_EXECUTABLE}"
            -P "${PROJECT_SOURCE_DIR}/tests/valgrind_check.cmake"
        COMMENT "Running Release CLI checks under Valgrind"
        DEPENDS memoptima
        USES_TERMINAL
        VERBATIM
    )
endif()

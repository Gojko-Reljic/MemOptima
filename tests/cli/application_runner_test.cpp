#include "cli/application_runner.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <new>
#include <sstream>
#include <streambuf>
#include <string>
#include <system_error>
#include <unistd.h>

namespace memoptima::cli {
namespace {

class RejectingOutputBuffer final : public std::streambuf {
  protected:
    int_type overflow(int_type) override { return traits_type::eof(); }

    std::streamsize xsputn(const char *, std::streamsize) override { return 0; }
};

class DeferredFailureOutputBuffer final : public std::stringbuf {
  protected:
    // Accept writes but fail synchronization to model a buffered standard-output failure.
    int sync() override { return -1; }
};

class ScopedStandardStreamBuffers final {
  public:
    ScopedStandardStreamBuffers(std::streambuf *standard_output, std::streambuf *standard_error)
        : original_output_{std::cout.rdbuf(standard_output)},
          original_error_{std::cerr.rdbuf(standard_error)} {}

    ~ScopedStandardStreamBuffers() {
        std::cout.rdbuf(original_output_);
        std::cerr.rdbuf(original_error_);
        std::cout.clear();
        std::cerr.clear();
    }

    ScopedStandardStreamBuffers(const ScopedStandardStreamBuffers &) = delete;
    ScopedStandardStreamBuffers &operator=(const ScopedStandardStreamBuffers &) = delete;

  private:
    std::streambuf *original_output_;
    std::streambuf *original_error_;
};

class ApplicationRunnerTest : public testing::Test {
  protected:
    void SetUp() override {
        directory_ = std::filesystem::temp_directory_path() /
                     ("memoptima-application-runner-" + std::to_string(::getpid()) + "-" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(std::filesystem::create_directory(directory_));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
        EXPECT_FALSE(error) << error.message();
    }

    [[nodiscard]] std::filesystem::path write_empty_trend_manifest() const {
        const auto artifact = directory_ / "evidence.jsonl";
        {
            std::ofstream output{artifact};
            EXPECT_TRUE(output.is_open());
            output
                << R"({"record_type":"session_start","schema_version":1,"application_version":"0.7.0","started_at_utc":"2026-01-01T00:00:00.000Z","requested_sample_count":3,"requested_interval_ms":"10000","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
                << '\n'
                << R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-01-01T00:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})"
                << '\n'
                << R"({"record_type":"sample","schema_version":1,"sample_sequence":2,"planned_offset_ms":"10000","captured_at_utc":"2026-01-01T00:00:10.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})"
                << '\n'
                << R"({"record_type":"sample","schema_version":1,"sample_sequence":3,"planned_offset_ms":"20000","captured_at_utc":"2026-01-01T00:00:20.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})"
                << '\n'
                << R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":3,"ended_at_utc":"2026-01-01T00:00:20.001Z","failure":null})"
                << '\n';
        }
        const auto manifest = directory_ / "manifest.json";
        std::ofstream output{manifest};
        EXPECT_TRUE(output.is_open());
        output << R"({"manifest_version":1,"artifacts":[{"path":"evidence.jsonl"}]})";
        return manifest;
    }

    std::filesystem::path directory_;
};

int throwing_application_entrypoint(int, char *[]) { throw std::bad_alloc{}; }

TEST(ApplicationRunner, ReportsAllocationExhaustionAsARuntimeError) {
    std::ostringstream standard_error;
    const ScopedStandardStreamBuffers redirected{std::cout.rdbuf(), standard_error.rdbuf()};

    EXPECT_EQ(
        run_application_with_runtime_error_boundary(0, nullptr, throwing_application_entrypoint),
        1);
    EXPECT_EQ(standard_error.str(), "Error: insufficient memory to complete the operation.\n");
}

TEST(ApplicationRunner, ReportsAnUncertainContainerAbsenceWhenScanEntriesWereNotRetained) {
    EXPECT_EQ(format_unretained_container_lookup_error("container-id", 2),
              "Docker container 'container-id' was not found among retained scan entries; at least "
              "2 entries were not retained, so its absence cannot be confirmed");
}

TEST(ApplicationRunner, ReportsAConfirmedContainerAbsenceWhenEveryScanEntryWasRetained) {
    EXPECT_EQ(format_unretained_container_lookup_error("container-id", 0),
              "Docker container 'container-id' was not found in supported rootful Docker cgroup "
              "locations");
}

TEST_F(ApplicationRunnerTest, ReportsAStandardOutputFailureForTrendAnalysis) {
    const auto manifest = write_empty_trend_manifest();
    RejectingOutputBuffer rejecting_output;
    std::ostringstream standard_error;
    const ScopedStandardStreamBuffers redirected{&rejecting_output, standard_error.rdbuf()};

    std::array<std::string, 4U> argument_storage{"memoptima", "trends", "analyze",
                                                 manifest.string()};
    std::array<char *, 4U> arguments{};
    for (std::size_t index{}; index < arguments.size(); ++index)
        arguments[index] = argument_storage[index].data();

    EXPECT_EQ(run_application(static_cast<int>(arguments.size()), arguments.data()), 1);
    EXPECT_EQ(standard_error.str(),
              "Error: unable to write trend analysis table to standard output.\n");
}

TEST_F(ApplicationRunnerTest, ReportsADeferredStandardOutputFailureForTrendAnalysis) {
    const auto manifest = write_empty_trend_manifest();
    DeferredFailureOutputBuffer deferred_failure_output;
    std::ostringstream standard_error;
    const ScopedStandardStreamBuffers redirected{&deferred_failure_output, standard_error.rdbuf()};

    std::array<std::string, 4U> argument_storage{"memoptima", "trends", "analyze",
                                                 manifest.string()};
    std::array<char *, 4U> arguments{};
    for (std::size_t index{}; index < arguments.size(); ++index)
        arguments[index] = argument_storage[index].data();

    EXPECT_EQ(run_application(static_cast<int>(arguments.size()), arguments.data()), 1);
    EXPECT_EQ(standard_error.str(),
              "Error: unable to write trend analysis table to standard output.\n");
}

TEST_F(ApplicationRunnerTest, ReportsImmediateAndDeferredTrendSignalOutputFailures) {
    const auto manifest = write_empty_trend_manifest();
    std::array<std::string, 5U> storage{"memoptima", "trends", "analyze", manifest.string(),
                                        "--signals"};
    std::array<char *, 5U> arguments{};
    for (std::size_t i{}; i < arguments.size(); ++i)
        arguments[i] = storage[i].data();

    const auto check = [&](std::streambuf &output) {
        std::ostringstream error;
        const ScopedStandardStreamBuffers redirected{&output, error.rdbuf()};
        EXPECT_EQ(run_application(static_cast<int>(arguments.size()), arguments.data()), 1);
        EXPECT_EQ(error.str(), "Error: unable to write trend signal report to standard output.\n");
    };
    RejectingOutputBuffer rejected;
    check(rejected);
    DeferredFailureOutputBuffer deferred;
    check(deferred);
    EXPECT_TRUE(deferred.str().starts_with("Sessions\n"));
}

TEST_F(ApplicationRunnerTest, ReportsAStandardOutputFailureForEvidenceInspection) {
    const auto manifest = write_empty_trend_manifest();
    const auto artifact = manifest.parent_path() / "evidence.jsonl";
    RejectingOutputBuffer rejecting_output;
    std::ostringstream standard_error;
    const ScopedStandardStreamBuffers redirected{&rejecting_output, standard_error.rdbuf()};

    std::array<std::string, 4U> argument_storage{"memoptima", "inspect", "evidence",
                                                 artifact.string()};
    std::array<char *, 4U> arguments{};
    for (std::size_t index{}; index < arguments.size(); ++index)
        arguments[index] = argument_storage[index].data();

    EXPECT_EQ(run_application(static_cast<int>(arguments.size()), arguments.data()), 1);
    EXPECT_EQ(standard_error.str(),
              "Error: unable to write evidence inspection report to standard output.\n");
}

TEST_F(ApplicationRunnerTest, ReportsADeferredStandardOutputFailureForEvidenceInspection) {
    const auto manifest = write_empty_trend_manifest();
    const auto artifact = manifest.parent_path() / "evidence.jsonl";
    DeferredFailureOutputBuffer deferred_failure_output;
    std::ostringstream standard_error;
    const ScopedStandardStreamBuffers redirected{&deferred_failure_output, standard_error.rdbuf()};

    std::array<std::string, 4U> argument_storage{"memoptima", "inspect", "evidence",
                                                 artifact.string()};
    std::array<char *, 4U> arguments{};
    for (std::size_t index{}; index < arguments.size(); ++index)
        arguments[index] = argument_storage[index].data();

    EXPECT_EQ(run_application(static_cast<int>(arguments.size()), arguments.data()), 1);
    EXPECT_EQ(standard_error.str(),
              "Error: unable to write evidence inspection report to standard output.\n");
}

} // namespace
} // namespace memoptima::cli

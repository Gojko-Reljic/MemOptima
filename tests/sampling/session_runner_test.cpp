#include <memoptima/sampling/output_contract.hpp>
#include <memoptima/sampling/session_runner.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace memoptima::sampling {
namespace {

using Json = nlohmann::json;

class SamplingSessionRunnerTest : public testing::Test {
  protected:
    void SetUp() override {
        const std::string unique_suffix =
            std::to_string(::getpid()) + "-" + std::to_string(next_directory_number_++);
        directory_ =
            std::filesystem::temp_directory_path() / ("memoptima-session-" + unique_suffix);
        ASSERT_TRUE(std::filesystem::create_directory(directory_));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
        EXPECT_FALSE(error) << error.message();
    }

    [[nodiscard]] std::filesystem::path output_path() const {
        return directory_ / "evidence.jsonl";
    }

  private:
    inline static std::uint64_t next_directory_number_{};
    std::filesystem::path directory_;
};

[[nodiscard]] DockerContainerScanResult empty_scan_result() {
    return {.containers = {}, .skipped_container_count = 0, .warnings = {}};
}

[[nodiscard]] DockerContainerScanResult oversized_scan_result() {
    const auto parsed_id = DockerContainerId::parse(std::string(64, 'a'));
    EXPECT_TRUE(parsed_id.has_value());

    return {
        .containers = {{
            .container_id = *parsed_id,
            .cgroup_path =
                std::string(static_cast<std::size_t>(kSamplingRecordMaximumBytes) + 1U, 'x'),
            .memory =
                {
                    .current_memory = CgroupByteMetric{1},
                    .limits = CgroupMemoryLimits{.high = CgroupMemoryLimitMetric{2},
                                                 .maximum = CgroupMemoryLimitMetric{3}},
                    .events = CgroupMemoryEvents{.high = CgroupEventMetric{0},
                                                 .maximum = CgroupEventMetric{0},
                                                 .oom = CgroupEventMetric{0},
                                                 .oom_kill = CgroupEventMetric{0}},
                    .composition = CgroupMemoryComposition{.anonymous = CgroupByteMetric{1},
                                                           .file_backed = CgroupByteMetric{0}},
                    .current_swap = CgroupByteMetric{0},
                    .pressure =
                        CgroupMemoryPressure{
                            .some = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}},
                            .full = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}},
                        },
                },
        }},
        .skipped_container_count = 0,
        .warnings = {},
    };
}

[[nodiscard]] SamplingSessionConfiguration configuration(const std::filesystem::path &output,
                                                         std::uint64_t count,
                                                         std::chrono::milliseconds interval) {
    const auto sampling_count = SamplingCount::create(count);
    const auto sampling_interval = SamplingInterval::create(interval);
    EXPECT_TRUE(sampling_count.has_value());
    EXPECT_TRUE(sampling_interval.has_value());
    return SamplingSessionConfiguration{
        .count = *sampling_count,
        .interval = *sampling_interval,
        .output_path = output,
    };
}

[[nodiscard]] std::vector<Json> read_records(const std::filesystem::path &path) {
    std::ifstream input{path};
    std::vector<Json> records;
    std::string line;
    while (std::getline(input, line)) {
        records.push_back(Json::parse(line));
    }
    return records;
}

SamplingSessionDependenciesV2 v2_dependencies() {
    return {.preflight = [] { return std::expected<void, std::string>{}; },
            .scan_containers = [] { return linux::DockerContainerScanResultV2{}; },
            .current_utc_time = [] { return std::chrono::system_clock::time_point{}; },
            .current_steady_time = [] { return std::chrono::steady_clock::time_point{}; },
            .sleep_for = [](std::chrono::milliseconds) {},
            .stop_requested = [] { return false; }};
}

TEST_F(SamplingSessionRunnerTest, V2InterruptBeforeCollectionUsesOnlyV2Boundaries) {
    auto dependencies = v2_dependencies();
    dependencies.stop_requested = [] { return true; };
    dependencies.scan_containers = [] {
        ADD_FAILURE() << "Interrupted session must not collect";
        return linux::DockerContainerScanResultV2{};
    };
    const auto result = run_sampling_session_v2(
        configuration(output_path(), 1, std::chrono::milliseconds{100}), dependencies);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->outcome, SamplingSessionOutcome::interrupted);
    const auto records = read_records(output_path());
    ASSERT_EQ(records.size(), 2U);
    EXPECT_EQ(records.front().at("schema_version"), 2);
    EXPECT_EQ(records.back().at("schema_version"), 2);
    EXPECT_EQ(records.back().at("outcome"), "interrupted");
    EXPECT_EQ(records.back().at("completed_sample_count"), 0);
}

TEST_F(SamplingSessionRunnerTest, V2RejectsInvalidScanPathBeforeSample) {
    auto dependencies = v2_dependencies();
    dependencies.scan_containers = [] {
        return std::unexpected(linux::CgroupMemoryV2PathError::invalid_relative_path);
    };
    const auto result = run_sampling_session_v2(
        configuration(output_path(), 1, std::chrono::milliseconds{100}), dependencies);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, SamplingSessionRunErrorCode::serialization_failed);
    EXPECT_EQ(read_records(output_path()).size(), 1U);
}

TEST_F(SamplingSessionRunnerTest, V2RejectsContradictoryCollectionBeforeSample) {
    auto dependencies = v2_dependencies();
    dependencies.scan_containers = [] {
        linux::DockerContainerScanResultV2 scan;
        linux::CgroupMemoryV2Collection memory{};
        memory.sources.at(0) = linux::CgroupMemoryV2SourceNotExposed{};
        memory.metrics.at(0) = std::uint64_t{42};
        scan.containers.push_back(
            {DockerContainerId::parse(std::string(64, 'a')).value(), "/docker/test", memory});
        return scan;
    };
    const auto result = run_sampling_session_v2(
        configuration(output_path(), 1, std::chrono::milliseconds{100}), dependencies);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, SamplingSessionRunErrorCode::serialization_failed);
    EXPECT_EQ(read_records(output_path()).size(), 1U);
}

TEST_F(SamplingSessionRunnerTest, V2ReservesFailedTerminalRecordForOversizedSample) {
    auto dependencies = v2_dependencies();
    dependencies.scan_containers = [] {
        linux::DockerContainerScanResultV2 scan;
        scan.containers.push_back(
            {DockerContainerId::parse(std::string(64, 'a')).value(),
             std::string(static_cast<std::size_t>(kSamplingRecordMaximumBytes) + 1U, 'x'),
             {}});
        return scan;
    };
    const auto result = run_sampling_session_v2(
        configuration(output_path(), 1, std::chrono::milliseconds{100}), dependencies);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->outcome, SamplingSessionOutcome::failed);
    const auto records = read_records(output_path());
    ASSERT_EQ(records.size(), 2U);
    EXPECT_EQ(records.back().at("schema_version"), 2);
    EXPECT_EQ(records.back().at("record_type"), "session_end");
    EXPECT_EQ(records.back().at("completed_sample_count"), 0);
    EXPECT_EQ(records.back().at("failure").at("code"), "output_size_limit_reached");
}

TEST_F(SamplingSessionRunnerTest, SchemaOneWritesOnlyTheCombinedScanCount) {
    const SamplingSessionDependencies dependencies{
        .preflight = [] { return std::expected<void, std::string>{}; },
        .scan_containers =
            [] {
                return DockerContainerScanResult{.containers = {},
                                                 .skipped_container_count = 5U,
                                                 .warnings = {},
                                                 .invalid_container_id_entry_count = 2U,
                                                 .container_limit_omitted_entry_count = 3U};
            },
        .current_utc_time = [] { return std::chrono::system_clock::time_point{}; },
        .current_steady_time = [] { return std::chrono::steady_clock::time_point{}; },
        .sleep_for = [](std::chrono::milliseconds) {},
        .stop_requested = [] { return false; },
    };
    const auto result = run_sampling_session(
        configuration(output_path(), 1, std::chrono::milliseconds{100}), dependencies);
    ASSERT_TRUE(result.has_value());
    const auto records = read_records(output_path());
    ASSERT_EQ(records.size(), 3U);
    const auto &sample = records.at(1);
    EXPECT_EQ(sample.at("schema_version"), 1);
    EXPECT_EQ(sample.at("skipped_container_count"), "5");
    EXPECT_FALSE(sample.contains("invalid_container_id_entry_count"));
    EXPECT_FALSE(sample.contains("container_limit_omitted_entry_count"));
}

TEST_F(SamplingSessionRunnerTest, WritesImmediateFixedRateSamplesAndACompletedTerminalRecord) {
    auto steady_now = std::chrono::steady_clock::time_point{};
    const auto epoch = std::chrono::system_clock::time_point{};
    std::uint32_t scan_count{};
    const SamplingSessionDependencies dependencies{
        .preflight = [] { return std::expected<void, std::string>{}; },
        .scan_containers =
            [&] {
                ++scan_count;
                return empty_scan_result();
            },
        .current_utc_time =
            [&] {
                return epoch + std::chrono::duration_cast<std::chrono::system_clock::duration>(
                                   steady_now.time_since_epoch());
            },
        .current_steady_time = [&] { return steady_now; },
        .sleep_for = [&](std::chrono::milliseconds duration) { steady_now += duration; },
        .stop_requested = [] { return false; },
    };

    const auto result = run_sampling_session(
        configuration(output_path(), 3, std::chrono::milliseconds{100}), dependencies);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->outcome, SamplingSessionOutcome::completed);
    EXPECT_EQ(result->completed_sample_count, 3U);
    EXPECT_FALSE(result->failure.has_value());
    EXPECT_EQ(scan_count, 3U);

    const std::vector<Json> records = read_records(output_path());
    ASSERT_EQ(records.size(), 5U);
    EXPECT_EQ(records.at(0).at("record_type"), "session_start");
    EXPECT_EQ(records.at(1).at("planned_offset_ms"), "0");
    EXPECT_EQ(records.at(1).at("schedule_delay_ms"), "0");
    EXPECT_EQ(records.at(2).at("planned_offset_ms"), "100");
    EXPECT_EQ(records.at(2).at("schedule_delay_ms"), "0");
    EXPECT_EQ(records.at(3).at("planned_offset_ms"), "200");
    EXPECT_EQ(records.at(4).at("record_type"), "session_end");
    EXPECT_EQ(records.at(4).at("outcome"), "completed");
}

TEST_F(SamplingSessionRunnerTest, RecordsCollectionDelayAndWritesAnInterruptedTerminalRecord) {
    auto steady_now = std::chrono::steady_clock::time_point{};
    const auto epoch = std::chrono::system_clock::time_point{};
    std::uint32_t scan_count{};
    const SamplingSessionDependencies dependencies{
        .preflight = [] { return std::expected<void, std::string>{}; },
        .scan_containers =
            [&] {
                ++scan_count;
                steady_now += std::chrono::milliseconds{130};
                return empty_scan_result();
            },
        .current_utc_time =
            [&] {
                return epoch + std::chrono::duration_cast<std::chrono::system_clock::duration>(
                                   steady_now.time_since_epoch());
            },
        .current_steady_time = [&] { return steady_now; },
        .sleep_for = [&](std::chrono::milliseconds duration) { steady_now += duration; },
        .stop_requested = [&] { return scan_count >= 2; },
    };

    const auto result = run_sampling_session(
        configuration(output_path(), 3, std::chrono::milliseconds{100}), dependencies);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->outcome, SamplingSessionOutcome::interrupted);
    EXPECT_EQ(result->completed_sample_count, 2U);
    EXPECT_EQ(scan_count, 2U);

    const std::vector<Json> records = read_records(output_path());
    ASSERT_EQ(records.size(), 4U);
    EXPECT_EQ(records.at(2).at("planned_offset_ms"), "100");
    EXPECT_EQ(records.at(2).at("schedule_delay_ms"), "30");
    EXPECT_EQ(records.at(3).at("outcome"), "interrupted");
    EXPECT_EQ(records.at(3).at("completed_sample_count"), 2);
}

TEST_F(SamplingSessionRunnerTest, PerformsPreflightBeforeCreatingAnArtifact) {
    const SamplingSessionDependencies dependencies{
        .preflight = [] -> std::expected<void, std::string> {
            return std::unexpected("The cgroup v2 memory controller is unavailable.");
        },
        .scan_containers = [] { return empty_scan_result(); },
        .current_utc_time = [] { return std::chrono::system_clock::time_point{}; },
        .current_steady_time = [] { return std::chrono::steady_clock::time_point{}; },
        .sleep_for = [](std::chrono::milliseconds) {},
        .stop_requested = [] { return false; },
    };

    const std::filesystem::path output = output_path();
    const auto result = run_sampling_session(
        configuration(output, 1, std::chrono::milliseconds{100}), dependencies);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, SamplingSessionRunErrorCode::preflight_failed);
    EXPECT_FALSE(std::filesystem::exists(output));
}

TEST_F(SamplingSessionRunnerTest, WritesFailedTerminalRecordWhenSampleExceedsPerRecordLimit) {
    const auto timestamp = std::chrono::system_clock::time_point{};
    const SamplingSessionDependencies dependencies{
        .preflight = [] { return std::expected<void, std::string>{}; },
        .scan_containers = [] { return oversized_scan_result(); },
        .current_utc_time = [&] { return timestamp; },
        .current_steady_time = [] { return std::chrono::steady_clock::time_point{}; },
        .sleep_for = [](std::chrono::milliseconds) {},
        .stop_requested = [] { return false; },
    };

    const auto result = run_sampling_session(
        configuration(output_path(), 1, std::chrono::milliseconds{100}), dependencies);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->outcome, SamplingSessionOutcome::failed);
    EXPECT_EQ(result->completed_sample_count, 0U);
    ASSERT_TRUE(result->failure.has_value());
    EXPECT_EQ(result->failure->code, SamplingSessionFailureCode::output_size_limit_reached);
    EXPECT_EQ(result->failure->detail,
              "The JSON Lines record exceeds the configured per-record size limit.");

    const std::vector<Json> records = read_records(output_path());
    ASSERT_EQ(records.size(), 2U);
    EXPECT_EQ(records.at(0).at("record_type"), "session_start");
    EXPECT_EQ(records.at(1).at("record_type"), "session_end");
    EXPECT_EQ(records.at(1).at("outcome"), "failed");
    EXPECT_EQ(records.at(1).at("completed_sample_count"), 0);
    EXPECT_EQ(records.at(1).at("failure").at("code"), "output_size_limit_reached");
    EXPECT_EQ(records.at(1).at("failure").at("detail"),
              "The JSON Lines record exceeds the configured per-record size limit.");
}

} // namespace
} // namespace memoptima::sampling

#include <memoptima/forecast/evidence_forecast.hpp>
#include <memoptima/sampling/jsonl_serializer.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace memoptima::forecast {
namespace {

using Json = nlohmann::ordered_json;

constexpr std::string_view kId{"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};

CgroupMetricReadError unavailable(std::string source) {
    return {.code = CgroupMetricReadErrorCode::file_read_failed,
            .source_name = std::move(source),
            .detail = "Fixture metric unavailable."};
}

DockerContainerMemorySnapshot snapshot(std::uint64_t current, std::optional<std::uint64_t> maximum,
                                       bool current_available = true,
                                       bool maximum_available = true) {
    const auto id = DockerContainerId::parse(kId);
    EXPECT_TRUE(id.has_value());
    return {
        .container_id = *id,
        .cgroup_path = "/sys/fs/cgroup/docker/a",
        .memory = {
            .current_memory = current_available ? CgroupByteMetric{current}
                                                : CgroupByteMetric{std::unexpected(
                                                      unavailable("memory.current"))},
            .limits = {.high = CgroupMemoryLimitMetric{std::optional<std::uint64_t>{}},
                       .maximum = maximum_available ? CgroupMemoryLimitMetric{maximum}
                                                    : CgroupMemoryLimitMetric{std::unexpected(
                                                          unavailable("memory.max"))}},
            .events = {.high = CgroupEventMetric{0},
                       .maximum = CgroupEventMetric{0},
                       .oom = CgroupEventMetric{0},
                       .oom_kill = CgroupEventMetric{0}},
            .composition = {.anonymous = CgroupByteMetric{0}, .file_backed = CgroupByteMetric{0}},
            .current_swap = CgroupByteMetric{0},
            .pressure = {.some = CgroupMetric<CgroupPressureLine>{std::unexpected(
                             unavailable("memory.pressure"))},
                         .full = CgroupMetric<CgroupPressureLine>{
                             std::unexpected(unavailable("memory.pressure"))}}}};
}

std::filesystem::path
write_artifact(const std::vector<std::optional<DockerContainerMemorySnapshot>> &samples,
               std::chrono::seconds interval_duration = std::chrono::seconds{10}) {
    static std::atomic<unsigned> next_artifact_number{};
    const auto path = std::filesystem::temp_directory_path() /
                      ("memoptima-forecast-" + std::to_string(::getpid()) + "-" +
                       std::to_string(next_artifact_number++) + ".jsonl");
    const auto count = sampling::SamplingCount::create(samples.size());
    const auto interval = sampling::SamplingInterval::create(interval_duration);
    EXPECT_TRUE(count.has_value());
    EXPECT_TRUE(interval.has_value());
    std::ofstream output{path};
    output << *sampling::serialize_session_start(*count, *interval, {}) << '\n';
    for (std::size_t index{}; index < samples.size(); ++index) {
        std::vector<sampling::DockerContainerEvidence> containers;
        if (samples[index].has_value())
            containers.push_back(sampling::DockerContainerEvidence::create(*samples[index]));
        const auto sequence = sampling::SamplingCount::create(index + 1);
        const auto sample = sampling::SamplingEvidenceSample::create(
            *sequence, interval_duration * index,
            std::chrono::system_clock::time_point{interval_duration * index}, {},
            std::move(containers), 0, {});
        output << *sampling::serialize_sample(sample) << '\n';
    }
    output << *sampling::serialize_session_end(
                  sampling::SamplingSessionOutcome::completed, samples.size(),
                  std::chrono::system_clock::time_point{interval_duration * samples.size()},
                  std::nullopt)
           << '\n';
    return path;
}

std::filesystem::path fixture(const char *name) {
    return std::filesystem::path{MEMOPTIMA_FORECAST_FIXTURES} / name;
}

TEST(EvidenceForecast, OptionalV2SourceFailuresPreserveVersionOneForecast) {
    const auto v1 = forecast_evidence_artifact(fixture("forecast_v1.jsonl"));
    const auto v2 = forecast_evidence_artifact(fixture("forecast_v2.jsonl"));
    ASSERT_TRUE(v1.has_value()) << v1.error().detail;
    ASSERT_TRUE(v2.has_value()) << v2.error().detail;
    EXPECT_EQ(v2->sample_count, v1->sample_count);
    EXPECT_EQ(v2->incomplete, v1->incomplete);
    ASSERT_EQ(v1->containers.size(), 1U);
    ASSERT_EQ(v2->containers.size(), 1U);
    const auto &expected = v1->containers.front();
    const auto &actual = v2->containers.front();
    EXPECT_EQ(actual.container_id, expected.container_id);
    EXPECT_EQ(actual.observed_sample_count, expected.observed_sample_count);
    EXPECT_EQ(actual.status, EvidenceForecastStatus::available);
    EXPECT_EQ(actual.status, expected.status);
    EXPECT_EQ(actual.growth_bytes_per_second, expected.growth_bytes_per_second);
    EXPECT_EQ(actual.estimated_time_to_memory_max, expected.estimated_time_to_memory_max);
    EXPECT_EQ(actual.estimated_time_to_memory_max, std::chrono::seconds{5});
}

TEST(EvidenceForecast, HandAuthoredNotExposedRequiredMetricsHaveNoEstimate) {
    // The production collector cannot emit this state for required single-value files.
    const auto result = forecast_evidence_artifact(fixture("forecast_v2_not_exposed.jsonl"));
    ASSERT_TRUE(result.has_value()) << result.error().detail;
    ASSERT_EQ(result->containers.size(), 2U);
    EXPECT_EQ(result->containers.front().status,
              EvidenceForecastStatus::unavailable_current_memory);
    EXPECT_EQ(result->containers.back().status, EvidenceForecastStatus::unavailable_memory_max);
    for (const auto &row : result->containers) {
        EXPECT_FALSE(row.growth_bytes_per_second.has_value());
        EXPECT_FALSE(row.estimated_time_to_memory_max.has_value());
    }
}

class V2ForecastTest : public testing::Test {
  protected:
    void SetUp() override {
        std::ifstream input{fixture("forecast_v2.jsonl")};
        std::string line;
        while (std::getline(input, line))
            records.push_back(Json::parse(line));
        ASSERT_EQ(records.size(), 5U);
    }

    auto forecast() const {
        const auto path = std::filesystem::temp_directory_path() /
                          ("memoptima-forecast-v2-" + std::to_string(::getpid()) + ".jsonl");
        {
            std::ofstream output{path};
            for (const auto &record : records)
                output << record.dump() << '\n';
        }
        auto result = forecast_evidence_artifact(path);
        std::filesystem::remove(path);
        return result;
    }

    void expect_unavailable(EvidenceForecastStatus status) const {
        const auto result = forecast();
        ASSERT_TRUE(result.has_value()) << result.error().detail;
        ASSERT_EQ(result->containers.size(), 1U);
        const auto &row = result->containers.front();
        EXPECT_EQ(row.status, status);
        EXPECT_FALSE(row.growth_bytes_per_second.has_value());
        EXPECT_FALSE(row.estimated_time_to_memory_max.has_value());
    }

    std::vector<Json> records;
};

TEST_F(V2ForecastTest, RetainsEligibilityAndStatusRules) {
    auto &middle = records.at(2);
    const auto original = middle;
    middle["containers"][0]["memory"]["max_bytes"] = "max";
    expect_unavailable(EvidenceForecastStatus::not_applicable_unlimited_memory_max);
    middle["containers"][0]["memory"]["max_bytes"] = "500";
    expect_unavailable(EvidenceForecastStatus::unavailable_unstable_memory_max);
    middle = original;
    middle["captured_at_utc"] = records.at(1).at("captured_at_utc");
    expect_unavailable(EvidenceForecastStatus::unavailable_non_increasing_timestamps);
    middle = original;
    middle["containers"] = Json::array();
    expect_unavailable(EvidenceForecastStatus::unavailable_container_not_observed_continuously);
}

TEST_F(V2ForecastTest, RequiredSourceFailureClearsEstimates) {
    auto &memory = records.at(3)["containers"][0]["memory"];
    const auto original = memory;
    for (const std::string source : {"current", "max"}) {
        memory = original;
        memory[source + "_bytes"] = nullptr;
        auto &sources = memory.at("unavailable_sources");
        const Json diagnostic{{"source", "memory." + source},
                              {"code", "read_failed"},
                              {"detail", "The source file could not be read."}};
        sources.insert(sources.begin(), diagnostic);
        expect_unavailable(source == "current" ? EvidenceForecastStatus::unavailable_current_memory
                                               : EvidenceForecastStatus::unavailable_memory_max);
    }
}

TEST_F(V2ForecastTest, GroupsLayoutsByCanonicalIdAndRejectsEitherConflict) {
    auto &entries = records.at(1).at("containers");
    auto duplicate = entries.at(0);
    duplicate["container_id"] = std::string(64, 'A');
    duplicate["cgroup_path"] = "/system.slice/docker-" + std::string(kId) + ".scope";
    duplicate["memory"]["stat"]["file_backed_bytes"] = "99";
    entries.push_back(duplicate);
    records.at(2)["containers"][0]["cgroup_path"] = duplicate.at("cgroup_path");
    records.pop_back();
    const auto result = forecast();
    ASSERT_TRUE(result.has_value()) << result.error().detail;
    EXPECT_TRUE(result->incomplete);
    ASSERT_EQ(result->containers.size(), 1U);
    EXPECT_EQ(result->containers.front().observed_sample_count, 3U);
    EXPECT_EQ(result->containers.front().estimated_time_to_memory_max, std::chrono::seconds{5});
    for (const auto *field : {"current_bytes", "max_bytes"}) {
        entries.at(1) = duplicate;
        entries.at(1)["memory"][field] = "401";
        const auto conflict = forecast();
        ASSERT_FALSE(conflict.has_value());
        EXPECT_EQ(
            conflict.error().detail,
            "Line 2: a canonical container ID has conflicting memory observations in one sample.");
    }
}

TEST(EvidenceForecast, ForecastsAndReportsEvidenceAvailability) {
    const auto path = write_artifact({snapshot(100, 400), snapshot(200, 400), snapshot(300, 400)});
    const auto result = forecast_evidence_artifact(path);
    ASSERT_TRUE(result.has_value());
    ASSERT_EQ(result->containers.size(), 1U);
    EXPECT_EQ(result->containers[0].status, EvidenceForecastStatus::available);
    EXPECT_EQ(result->containers[0].estimated_time_to_memory_max, std::chrono::seconds{10});
    std::filesystem::remove(path);
}

TEST(EvidenceForecast, CanonicalizesAndGroupsContainerIdentifiersRegardlessOfLetterCase) {
    const auto path = write_artifact({snapshot(100, 400), snapshot(200, 400), snapshot(300, 400)});
    std::vector<std::string> records;
    {
        std::ifstream input{path};
        std::string record;
        while (std::getline(input, record)) {
            records.push_back(std::move(record));
        }
    }
    ASSERT_EQ(records.size(), 5U);
    const std::vector<std::string> identifiers{
        std::string{kId}, std::string(64, 'A'),
        "AaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAa"};
    const std::vector<std::string> duplicate_identifiers{
        std::string(64, 'A'), "AaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAa",
        std::string{kId}};
    for (std::size_t index{}; index < identifiers.size(); ++index) {
        Json sample_record = Json::parse(records[index + 1U]);
        sample_record.at("containers").at(0).at("container_id") = identifiers[index];
        Json duplicate = sample_record.at("containers").at(0);
        duplicate.at("container_id") = duplicate_identifiers[index];
        sample_record.at("containers").push_back(std::move(duplicate));
        records[index + 1U] = sample_record.dump();
    }
    {
        std::ofstream output{path, std::ios::trunc};
        for (const auto &record : records) {
            output << record << '\n';
        }
    }

    const auto result = forecast_evidence_artifact(path);

    ASSERT_TRUE(result.has_value()) << result.error().detail;
    ASSERT_EQ(result->containers.size(), 1U);
    EXPECT_EQ(result->containers.front().container_id, kId);
    EXPECT_EQ(result->containers.front().observed_sample_count, 3U);
    EXPECT_EQ(result->containers.front().status, EvidenceForecastStatus::available);
    std::filesystem::remove(path);
}

TEST(EvidenceForecast, RejectsConflictingSameSampleCanonicalIdentifierObservations) {
    const auto path = write_artifact({snapshot(100, 400), snapshot(200, 400), snapshot(300, 400)});
    std::vector<std::string> records;
    {
        std::ifstream input{path};
        std::string record;
        while (std::getline(input, record)) {
            records.push_back(std::move(record));
        }
    }
    ASSERT_EQ(records.size(), 5U);
    Json first_sample = Json::parse(records[1]);
    Json conflicting_duplicate = first_sample.at("containers").at(0);
    conflicting_duplicate.at("container_id") = std::string(64, 'A');
    conflicting_duplicate.at("memory").at("current_bytes") = "101";
    first_sample.at("containers").push_back(std::move(conflicting_duplicate));
    records[1] = first_sample.dump();
    {
        std::ofstream output{path, std::ios::trunc};
        for (const auto &record : records) {
            output << record << '\n';
        }
    }

    const auto result = forecast_evidence_artifact(path);

    ASSERT_FALSE(result.has_value());
    EXPECT_NE(result.error().detail.find("conflicting memory observations"), std::string::npos);
    std::filesystem::remove(path);
}

TEST(EvidenceForecast, RejectsDiscontinuousUnlimitedUnavailableUnstableAndFallingSeries) {
    const auto discontinuous =
        write_artifact({snapshot(100, 400), std::nullopt, snapshot(300, 400)});
    const auto unlimited = write_artifact(
        {snapshot(100, std::nullopt), snapshot(200, std::nullopt), snapshot(300, std::nullopt)});
    const auto unavailable_current =
        write_artifact({snapshot(100, 400, false), snapshot(200, 400), snapshot(300, 400)});
    const auto unstable =
        write_artifact({snapshot(100, 400), snapshot(200, 500), snapshot(300, 400)});
    const auto falling =
        write_artifact({snapshot(300, 400), snapshot(200, 400), snapshot(100, 400)});
    EXPECT_EQ(forecast_evidence_artifact(discontinuous)->containers[0].status,
              EvidenceForecastStatus::unavailable_container_not_observed_continuously);
    EXPECT_EQ(forecast_evidence_artifact(unlimited)->containers[0].status,
              EvidenceForecastStatus::not_applicable_unlimited_memory_max);
    EXPECT_EQ(forecast_evidence_artifact(unavailable_current)->containers[0].status,
              EvidenceForecastStatus::unavailable_current_memory);
    EXPECT_EQ(forecast_evidence_artifact(unstable)->containers[0].status,
              EvidenceForecastStatus::unavailable_unstable_memory_max);
    EXPECT_EQ(forecast_evidence_artifact(falling)->containers[0].status,
              EvidenceForecastStatus::unavailable_non_positive_growth);
    std::filesystem::remove(discontinuous);
    std::filesystem::remove(unlimited);
    std::filesystem::remove(unavailable_current);
    std::filesystem::remove(unstable);
    std::filesystem::remove(falling);
}

TEST(EvidenceForecast, ReportsInsufficientObservationCountAndWindow) {
    const auto insufficient_count = write_artifact({snapshot(100, 400)});
    const auto insufficient_window = write_artifact(
        {snapshot(100, 400), snapshot(200, 400), snapshot(300, 400)}, std::chrono::seconds{1});

    EXPECT_EQ(forecast_evidence_artifact(insufficient_count)->containers[0].status,
              EvidenceForecastStatus::unavailable_insufficient_observations);
    EXPECT_EQ(forecast_evidence_artifact(insufficient_window)->containers[0].status,
              EvidenceForecastStatus::unavailable_insufficient_observation_window);

    std::filesystem::remove(insufficient_count);
    std::filesystem::remove(insufficient_window);
}

TEST(EvidenceForecast, ClearsEstimatesWhenALaterMetricBecomesUnavailable) {
    const auto unavailable_current = write_artifact(
        {snapshot(100, 400), snapshot(200, 400), snapshot(300, 400), snapshot(300, 400, false)});
    const auto unavailable_maximum =
        write_artifact({snapshot(100, 400), snapshot(200, 400), snapshot(300, 400),
                        snapshot(300, 400, true, false)});

    const auto current_result = forecast_evidence_artifact(unavailable_current);
    ASSERT_TRUE(current_result.has_value());
    ASSERT_EQ(current_result->containers.size(), 1U);
    EXPECT_EQ(current_result->containers[0].status,
              EvidenceForecastStatus::unavailable_current_memory);
    EXPECT_FALSE(current_result->containers[0].growth_bytes_per_second.has_value());
    EXPECT_FALSE(current_result->containers[0].estimated_time_to_memory_max.has_value());

    const auto maximum_result = forecast_evidence_artifact(unavailable_maximum);
    ASSERT_TRUE(maximum_result.has_value());
    ASSERT_EQ(maximum_result->containers.size(), 1U);
    EXPECT_EQ(maximum_result->containers[0].status, EvidenceForecastStatus::unavailable_memory_max);
    EXPECT_FALSE(maximum_result->containers[0].growth_bytes_per_second.has_value());
    EXPECT_FALSE(maximum_result->containers[0].estimated_time_to_memory_max.has_value());

    std::filesystem::remove(unavailable_current);
    std::filesystem::remove(unavailable_maximum);
}

} // namespace
} // namespace memoptima::forecast

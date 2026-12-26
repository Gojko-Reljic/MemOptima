#include <memoptima/evidence/artifact_catalog.hpp>
#include <memoptima/sampling/evidence_models.hpp>
#include <memoptima/sampling/jsonl_serializer.hpp>
#include <memoptima/sampling/sampling_configuration.hpp>
#include <memoptima/trends/trend_analysis_service.hpp>
#include <memoptima/trends/trend_signal_analysis.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace memoptima::trends {
namespace {

class TrendAnalysisServiceTest : public testing::Test {
  protected:
    void SetUp() override {
        directory_ = std::filesystem::temp_directory_path() /
                     ("memoptima-trend-service-" + std::to_string(::getpid()) + "-" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(std::filesystem::create_directory(directory_));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
        EXPECT_FALSE(error) << error.message();
    }

    [[nodiscard]] DockerContainerMemorySnapshot
    snapshot(std::string_view id, std::string cgroup_path, std::uint64_t current_bytes) {
        const auto parsed_id = DockerContainerId::parse(id);
        EXPECT_TRUE(parsed_id.has_value());
        return {
            .container_id = *parsed_id,
            .cgroup_path = std::move(cgroup_path),
            .memory = {
                .current_memory = CgroupByteMetric{current_bytes},
                .limits = {.high = CgroupMemoryLimitMetric{std::optional<std::uint64_t>{}},
                           .maximum = CgroupMemoryLimitMetric{400}},
                .events = {.high = CgroupEventMetric{0},
                           .maximum = CgroupEventMetric{0},
                           .oom = CgroupEventMetric{0},
                           .oom_kill = CgroupEventMetric{0}},
                .composition = {.anonymous = CgroupByteMetric{0},
                                .file_backed = CgroupByteMetric{0}},
                .current_swap = CgroupByteMetric{0},
                .pressure = {
                    .some = CgroupMetric<CgroupPressureLine>{std::unexpected(
                        CgroupMetricReadError{.code = CgroupMetricReadErrorCode::file_read_failed,
                                              .source_name = "memory.pressure",
                                              .detail = "Unavailable in fixture."})},
                    .full = CgroupMetric<CgroupPressureLine>{std::unexpected(
                        CgroupMetricReadError{.code = CgroupMetricReadErrorCode::file_read_failed,
                                              .source_name = "memory.pressure",
                                              .detail = "Unavailable in fixture."})}}}};
    }

    std::filesystem::path
    write_artifact(std::string filename, std::chrono::seconds start,
                   std::vector<std::vector<DockerContainerMemorySnapshot>> sample_containers,
                   bool incomplete) {
        const auto count = sampling::SamplingCount::create(sample_containers.size());
        const auto interval = sampling::SamplingInterval::create(std::chrono::seconds{10});
        EXPECT_TRUE(count.has_value());
        EXPECT_TRUE(interval.has_value());
        const auto path = directory_ / std::move(filename);
        std::ofstream output{path};
        EXPECT_TRUE(output.is_open());
        output << *sampling::serialize_session_start(*count, *interval,
                                                     std::chrono::system_clock::time_point{start})
               << '\n';
        for (std::size_t index{}; index < sample_containers.size(); ++index) {
            std::vector<sampling::DockerContainerEvidence> containers;
            for (auto &container : sample_containers[index]) {
                containers.push_back(
                    sampling::DockerContainerEvidence::create(std::move(container)));
            }
            const auto sequence = sampling::SamplingCount::create(index + 1U);
            EXPECT_TRUE(sequence.has_value());
            const auto sample = sampling::SamplingEvidenceSample::create(
                *sequence, std::chrono::seconds{10} * index,
                std::chrono::system_clock::time_point{start} + std::chrono::seconds{10} * index, {},
                std::move(containers), 0, {});
            output << *sampling::serialize_sample(sample) << '\n';
        }
        if (!incomplete) {
            output << *sampling::serialize_session_end(
                          sampling::SamplingSessionOutcome::completed, sample_containers.size(),
                          std::chrono::system_clock::time_point{start} +
                              std::chrono::seconds{10} * sample_containers.size(),
                          std::nullopt)
                   << '\n';
        }
        return path;
    }

    std::filesystem::path directory_;
};

using Records = std::vector<nlohmann::ordered_json>;

Records read_session(const std::string &name) {
    std::ifstream input{std::filesystem::path{MEMOPTIMA_FORECAST_FIXTURES} / name};
    Records records;
    for (std::string line; std::getline(input, line);)
        records.push_back(nlohmann::ordered_json::parse(line));
    return records;
}

void write_session(const std::filesystem::path &path, const Records &records) {
    std::ofstream output{path};
    for (const auto &record : records)
        output << record.dump() << '\n';
    output.close();
    ASSERT_TRUE(output);
}

void expect_projection(const TrendSignalAnalysis &signals, const TrendAnalysis &legacy) {
    EXPECT_EQ(signals.summary.epoch_count, legacy.summary.epoch_count);
    EXPECT_EQ(signals.summary.continuous_epoch_count, legacy.summary.continuous_epoch_count);
    EXPECT_EQ(signals.summary.sparse_epoch_count, legacy.summary.sparse_epoch_count);
    EXPECT_EQ(signals.summary.incomplete_epoch_count, legacy.summary.incomplete_epoch_count);
    EXPECT_EQ(signals.summary.rate_available_epoch_count,
              legacy.summary.rate_available_epoch_count);
    EXPECT_EQ(signals.summary.time_to_limit_available_epoch_count,
              legacy.summary.time_to_limit_available_epoch_count);
    ASSERT_EQ(signals.epochs.size(), legacy.epochs.size());
    for (std::size_t i = 0; i < legacy.epochs.size(); ++i) {
        const auto &row = signals.epochs.at(i).epoch;
        const auto &original = legacy.epochs.at(i);
        EXPECT_EQ(row.identity, original.identity);
        EXPECT_EQ(row.epoch_index, original.epoch_index);
        EXPECT_EQ(row.first_observed_at, original.first_observed_at);
        EXPECT_EQ(row.last_observed_at, original.last_observed_at);
        EXPECT_EQ(row.observation_count, original.observation_count);
        EXPECT_EQ(row.observation_window_ms, original.observation_window_ms);
        EXPECT_EQ(row.largest_gap_ms, original.largest_gap_ms);
        EXPECT_EQ(row.quality, original.quality);
        EXPECT_EQ(row.contains_incomplete_session, original.contains_incomplete_session);
        EXPECT_EQ(row.termination_reason, original.termination_reason);
        EXPECT_EQ(row.current_memory.first_bytes, original.current_memory.first_bytes);
        EXPECT_EQ(row.current_memory.last_bytes, original.current_memory.last_bytes);
        EXPECT_EQ(row.current_memory.rate_status, original.current_memory.rate_status);
        EXPECT_EQ(row.current_memory.growth_bytes_per_second,
                  original.current_memory.growth_bytes_per_second);
        EXPECT_EQ(row.maximum_memory.kind, original.maximum_memory.kind);
        EXPECT_EQ(row.maximum_memory.bytes, original.maximum_memory.bytes);
        EXPECT_EQ(row.time_to_limit.status, original.time_to_limit.status);
        EXPECT_EQ(row.time_to_limit.estimated_duration_ms,
                  original.time_to_limit.estimated_duration_ms);
    }
}

TEST_F(TrendAnalysisServiceTest, PreservesEpochAcrossVersionsInEitherOrder) {
    const auto early = directory_ / "z.jsonl";
    const auto late = directory_ / "a.jsonl";
    const evidence::ArtifactManifest manifest{.directory = directory_,
                                              .artifact_paths = {late, early}};
    for (const int first : {1, 2}) {
        for (const int second : {1, 2}) {
            SCOPED_TRACE(first * 10 + second);
            write_session(early, read_session("forecast_v" + std::to_string(first) + ".jsonl"));
            auto next = read_session("forecast_v" + std::to_string(second) + ".jsonl");
            ASSERT_EQ(next.size(), 5U);
            next.front()["started_at_utc"] = "2026-01-01T00:00:15.000Z";
            next[1]["captured_at_utc"] = "2026-01-01T00:00:15.000Z";
            next[2]["captured_at_utc"] = "2026-01-01T00:00:20.000Z";
            next[3]["captured_at_utc"] = "2026-01-01T00:00:25.000Z";
            next.pop_back();
            write_session(late, next);
            EXPECT_EQ(evidence::load_artifact_catalog(manifest).has_value(),
                      first == 1 && second == 1);
            const auto catalog = evidence::load_artifact_catalog_v1_v2(manifest);
            ASSERT_TRUE(catalog) << catalog.error().detail;
            ASSERT_EQ(catalog->sessions.size(), 2U);
            EXPECT_EQ(catalog->sessions.front().artifact_path, early);
            const auto analysis = analyze_trend_manifest(manifest);
            ASSERT_TRUE(analysis) << analysis.error().detail;
            ASSERT_EQ(analysis->epochs.size(), 1U);
            const auto signals = analyze_trend_signal_manifest(manifest);
            ASSERT_TRUE(signals) << signals.error().detail;
            expect_projection(*signals, *analysis);
            ASSERT_EQ(signals->sessions.size(), 2U);
            EXPECT_EQ(signals->sessions.front().schema_version, static_cast<unsigned>(first));
            EXPECT_EQ(signals->sessions.back().schema_version, static_cast<unsigned>(second));
            EXPECT_EQ(signals->sessions.back().manifest_index, 0U);
            EXPECT_TRUE(signals->sessions.back().incomplete);
            EXPECT_EQ(signals->sessions.back().requested_interval_ms, 5000U);
            ASSERT_EQ(signals->epochs.size(), 1U);
            const auto &row = signals->epochs.front();
            EXPECT_EQ(row.session_index, 1U);
            EXPECT_EQ(row.sample_sequence, 3U);
            EXPECT_EQ(row.anonymous.window.observation_count, second == 1 ? 0U : 3U);
            EXPECT_EQ(row.anonymous.window.break_reason, second == 1
                                                             ? TrendSignalBreak::absent_in_v1
                                                             : TrendSignalBreak::session_change);
            EXPECT_EQ(row.psi_some.status, second == 1 ? TrendSignalStatus::absent_in_v1
                                                       : TrendSignalStatus::unavailable);
            const auto &epoch = analysis->epochs.front();
            EXPECT_EQ(epoch.observation_count, 6U);
            EXPECT_EQ(epoch.observation_window_ms, 25000U);
            EXPECT_EQ(epoch.largest_gap_ms, 5000U);
            EXPECT_TRUE(epoch.contains_incomplete_session);
            EXPECT_EQ(epoch.current_memory.rate_status, TrendRateStatus::available);
            EXPECT_EQ(epoch.time_to_limit.status, TrendTimeToLimitStatus::available);
        }
    }
}

TEST_F(TrendAnalysisServiceTest, CrossVersionOverlapUsesFullIdentityAndPathTieBreaker) {
    const auto v1 = directory_ / "z.jsonl";
    const auto v2 = directory_ / "a.jsonl";
    const evidence::ArtifactManifest manifest{.directory = directory_, .artifact_paths = {v1, v2}};
    write_session(v1, read_session("forecast_v1.jsonl"));
    auto records = read_session("forecast_v2.jsonl");
    write_session(v2, records);
    const auto overlap = evidence::load_artifact_catalog_v1_v2(manifest);
    ASSERT_FALSE(overlap);
    EXPECT_EQ(overlap.error().code, evidence::ArtifactCatalogErrorCode::ambiguous_session_overlap);
    for (auto &record : records)
        if (record.contains("containers"))
            record["containers"][0]["cgroup_path"] = "/docker/other";
    write_session(v2, records);
    const auto catalog = evidence::load_artifact_catalog_v1_v2(manifest);
    ASSERT_TRUE(catalog);
    ASSERT_EQ(catalog->sessions.size(), 2U);
    EXPECT_EQ(catalog->sessions.front().artifact_path, v2);
    const auto result = analyze_trend_manifest(manifest);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->epochs.size(), 2U);
    auto &containers = records.at(1).at("containers");
    const auto duplicate = containers.at(0);
    containers.push_back(duplicate);
    write_session(v2, records);
    EXPECT_FALSE(analyze_trend_manifest(manifest));
}

TEST_F(TrendAnalysisServiceTest, V2MissingCurrentAndMaximumHaveDifferentEffects) {
    const auto path = directory_ / "v2.jsonl";
    const evidence::ArtifactManifest manifest{.directory = directory_, .artifact_paths = {path}};
    write_session(path, read_session("forecast_v2_not_exposed.jsonl"));
    const auto hand_authored = analyze_trend_manifest(manifest);
    ASSERT_TRUE(hand_authored);
    ASSERT_EQ(hand_authored->epochs.size(), 1U);
    EXPECT_EQ(hand_authored->epochs.front().time_to_limit.status,
              TrendTimeToLimitStatus::unavailable_maximum);
    for (const std::string source : {"current", "max"}) {
        auto records = read_session("forecast_v2.jsonl");
        for (std::size_t i = 1; i <= 3; ++i) {
            if (source == "current" && i != 2)
                continue;
            auto &memory = records.at(i)["containers"][0]["memory"];
            memory[source + "_bytes"] = nullptr;
            auto &sources = memory.at("unavailable_sources");
            const nlohmann::ordered_json failure{{"source", "memory." + source},
                                                 {"code", "read_failed"},
                                                 {"detail", "The source file could not be read."}};
            sources.insert(sources.begin(), failure);
        }
        write_session(path, records);
        const auto result = analyze_trend_manifest(manifest);
        ASSERT_TRUE(result) << result.error().detail;
        const auto signals = analyze_trend_signal_manifest(manifest);
        ASSERT_TRUE(signals);
        expect_projection(*signals, *result);
        if (source == "current") {
            ASSERT_EQ(signals->epochs.size(), 2U);
            EXPECT_EQ(signals->epochs.front().sample_sequence, 1U);
            EXPECT_EQ(signals->epochs.back().sample_sequence, 3U);
            ASSERT_EQ(result->epochs.size(), 2U);
            EXPECT_EQ(result->epochs.front().termination_reason,
                      TrendContinuityBreakReason::current_memory_unavailable);
        } else {
            ASSERT_EQ(result->epochs.size(), 1U);
            EXPECT_EQ(result->epochs.front().current_memory.growth_bytes_per_second, 20.0);
            EXPECT_EQ(result->epochs.front().time_to_limit.status,
                      TrendTimeToLimitStatus::unavailable_maximum);
        }
    }
}

TEST_F(TrendAnalysisServiceTest, V2PreservesContinuityAndLimitRules) {
    const auto path = directory_ / "v2.jsonl";
    const auto original = read_session("forecast_v2.jsonl");
    auto records = original;
    const auto analyze = [&] {
        write_session(path, records);
        return analyze_trend_manifest({.directory = directory_, .artifact_paths = {path}});
    };
    records.at(2)["containers"] = nlohmann::ordered_json::array();
    const auto gap = analyze();
    ASSERT_TRUE(gap);
    ASSERT_EQ(gap->epochs.size(), 1U);
    EXPECT_EQ(gap->epochs.front().largest_gap_ms, 10000U);
    records = original;
    records.at(2)["captured_at_utc"] = original.at(1).at("captured_at_utc");
    const auto tie = analyze();
    ASSERT_TRUE(tie);
    ASSERT_EQ(tie->epochs.size(), 2U);
    EXPECT_EQ(tie->epochs.front().termination_reason,
              TrendContinuityBreakReason::non_increasing_timestamp);
    records = original;
    records.at(3)["containers"][0]["memory"]["max_bytes"] = "max";
    const auto changed = analyze();
    ASSERT_TRUE(changed);
    ASSERT_EQ(changed->epochs.size(), 2U);
    EXPECT_EQ(changed->epochs.front().termination_reason,
              TrendContinuityBreakReason::memory_maximum_changed);
    EXPECT_EQ(changed->epochs.back().time_to_limit.status,
              TrendTimeToLimitStatus::unlimited_maximum);
}

TEST_F(TrendAnalysisServiceTest, RejectsMalformedV2DuringCatalogConstruction) {
    const auto path = directory_ / "v2.jsonl";
    std::ofstream{path} << R"({"record_type":"session_start","schema_version":2})" << '\n';
    const auto result = analyze_trend_manifest({.directory = directory_, .artifact_paths = {path}});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, TrendAnalysisErrorCode::catalog_failed);
    EXPECT_EQ(result.error().artifact_path, path);
    const auto signals = analyze_trend_signal_manifest({directory_, {path}});
    ASSERT_FALSE(signals);
    EXPECT_EQ(signals.error().code, TrendAnalysisErrorCode::catalog_failed);
    EXPECT_EQ(signals.error().artifact_path, path);
}

TEST_F(TrendAnalysisServiceTest, ReplaysCompleteAndIncompleteCatalogSessions) {
    constexpr std::string_view complete_id{
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    constexpr std::string_view incomplete_id{
        "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"};
    const auto complete =
        write_artifact("complete.jsonl", std::chrono::seconds{0},
                       {{snapshot(std::string{complete_id}, "/docker/complete", 100)},
                        {snapshot(std::string{complete_id}, "/docker/complete", 200)},
                        {snapshot(std::string{complete_id}, "/docker/complete", 300)}},
                       false);
    const auto incomplete =
        write_artifact("incomplete.jsonl", std::chrono::seconds{40},
                       {{snapshot(std::string{incomplete_id}, "/docker/incomplete", 100)}}, true);

    const auto analysis =
        analyze_trend_manifest({.directory = directory_, .artifact_paths = {complete, incomplete}});

    ASSERT_TRUE(analysis.has_value()) << analysis.error().detail;
    EXPECT_EQ(analysis->summary.epoch_count, 2U);
    EXPECT_EQ(analysis->summary.incomplete_epoch_count, 1U);
    EXPECT_EQ(analysis->summary.rate_available_epoch_count, 1U);
}

TEST_F(TrendAnalysisServiceTest, MapsInvalidCatalogArtifactToCatalogFailure) {
    const auto invalid = directory_ / "invalid.jsonl";
    std::ofstream output{invalid};
    ASSERT_TRUE(output.is_open());
    output << "not evidence\n";
    output.close();

    const auto analysis =
        analyze_trend_manifest({.directory = directory_, .artifact_paths = {invalid}});

    ASSERT_FALSE(analysis.has_value());
    EXPECT_EQ(analysis.error().code, TrendAnalysisErrorCode::catalog_failed);
    EXPECT_EQ(analysis.error().artifact_path, invalid);
}

TEST_F(TrendAnalysisServiceTest, MapsAnOversizedDirectManifestToCatalogFailure) {
    evidence::ArtifactManifest manifest{.directory = directory_, .artifact_paths = {}};
    manifest.artifact_paths.resize(evidence::kArtifactManifestMaximumArtifacts + 1U,
                                   directory_ / "unread-artifact.jsonl");

    const auto analysis = analyze_trend_manifest(manifest);

    ASSERT_FALSE(analysis.has_value());
    EXPECT_EQ(analysis.error().code, TrendAnalysisErrorCode::catalog_failed);
}

TEST_F(TrendAnalysisServiceTest, JoinsAllNineSignalsBeforeSortingDistinctPaths) {
    const auto path = directory_ / "signals.jsonl";
    auto records = read_session("forecast_v2.jsonl");
    const auto complete = read_session("schema_v2.jsonl").at(1).at("containers").at(0).at("memory");
    for (std::size_t i = 1; i <= 3; ++i) {
        auto &containers = records.at(i).at("containers");
        auto &memory = containers.at(0).at("memory");
        memory = complete;
        memory["current_bytes"] = std::to_string(i * 100U);
        memory["stat"]["anonymous_bytes"] = std::to_string(i * 5U);
        memory["stat"]["file_backed_bytes"] = std::to_string(40U - i * 10U);
        memory["stat"]["shmem_bytes"] = std::to_string(i * 15U);
        memory["swap"]["current_bytes"] = std::to_string(i * 20U);
        memory["psi"]["some"]["total_microseconds"] = std::to_string(i * 250000U);
        memory["psi"]["full"]["total_microseconds"] = std::to_string(i * 50000U);
        memory["stat"]["workingset_refault_anon"] = std::to_string(i);
        memory["stat"]["workingset_refault_file"] = std::to_string(i * 2U);
        memory["stat"]["pgmajfault"] = std::to_string(i * 3U);
        auto other = containers.at(0);
        other["cgroup_path"] = "/docker/first";
        other["memory"]["stat"]["anonymous_bytes"] = "0";
        containers.push_back(other);
        if (i == 2) {
            std::swap(containers.at(0), containers.at(1));
        }
    }
    write_session(path, records);
    const evidence::ArtifactManifest manifest{directory_, {path}};
    const auto result = analyze_trend_signal_manifest(manifest);
    ASSERT_TRUE(result) << result.error().detail;
    const auto legacy = analyze_trend_manifest(manifest);
    ASSERT_TRUE(legacy);
    expect_projection(*result, *legacy);
    ASSERT_EQ(result->epochs.size(), 2U);
    EXPECT_EQ(result->epochs.front().epoch.identity.cgroup_path, "/docker/first");
    EXPECT_EQ(result->epochs.front().anonymous.bytes_per_second, 0.0);
    const auto &row = result->epochs.back();
    EXPECT_EQ(row.epoch.identity.cgroup_path, "/docker/test");
    EXPECT_EQ(row.anonymous.bytes_per_second, 1.0);
    EXPECT_EQ(row.file_backed.bytes_per_second, -2.0);
    EXPECT_EQ(row.shmem.bytes_per_second, 3.0);
    EXPECT_EQ(row.swap.bytes_per_second, 4.0);
    EXPECT_EQ(row.swap.current_bytes_per_second, 20.0);
    EXPECT_EQ(row.psi_some.stall_percent, 5.0);
    EXPECT_EQ(row.psi_full.stall_percent, 1.0);
    EXPECT_EQ(row.refault_anon.delta_count, 1U);
    EXPECT_EQ(row.refault_file.delta_count, 2U);
    EXPECT_EQ(row.major_faults.delta_count, 3U);
}

TEST_F(TrendAnalysisServiceTest, RecordsRepeatedEmptySessionsWithoutMovingEndpoints) {
    const auto path = directory_ / "empty.jsonl";
    const auto early = directory_ / "early.jsonl";
    write_session(early, read_session("forecast_v1.jsonl"));
    auto empty = read_session("forecast_v2.jsonl");
    empty.resize(1);
    empty.front()["started_at_utc"] = "2026-01-01T00:01:00.000Z";
    write_session(path, empty);
    const auto result = analyze_trend_signal_manifest({directory_, {path, early, path}});
    ASSERT_TRUE(result) << result.error().detail;
    ASSERT_EQ(result->sessions.size(), 3U);
    EXPECT_EQ(result->sessions.at(0).manifest_index, 1U);
    EXPECT_EQ(result->sessions.at(1).manifest_index, 0U);
    EXPECT_EQ(result->sessions.at(2).manifest_index, 2U);
    EXPECT_TRUE(result->sessions.back().incomplete);
    EXPECT_EQ(result->sessions.back().schema_version, 2U);
    ASSERT_EQ(result->epochs.size(), 1U);
    EXPECT_EQ(result->epochs.front().session_index, 0U);
    EXPECT_FALSE(result->epochs.front().epoch.contains_incomplete_session);
}

TEST_F(TrendAnalysisServiceTest, TracksAbsenceAndReplacementsAtEqualCaptureTimes) {
    const auto path = directory_ / "gaps.jsonl";
    const evidence::ArtifactManifest manifest{directory_, {path}};
    auto records = read_session("forecast_v2.jsonl");
    records.pop_back();
    records.at(2)["containers"] = nlohmann::ordered_json::array();
    write_session(path, records);
    const auto gap = analyze_trend_signal_manifest(manifest);
    ASSERT_TRUE(gap);
    ASSERT_EQ(gap->epochs.size(), 1U);
    EXPECT_EQ(gap->epochs.front().anonymous.window.break_reason, TrendSignalBreak::identity_absent);
    EXPECT_EQ(gap->epochs.front().anonymous.window.observation_count, 1U);
    records.at(3)["captured_at_utc"] = records.at(1).at("captured_at_utc");
    write_session(path, records);
    const auto tie = analyze_trend_signal_manifest(manifest);
    ASSERT_TRUE(tie);
    ASSERT_EQ(tie->epochs.size(), 2U);
    EXPECT_EQ(tie->epochs.front().sample_sequence, 1U);
    EXPECT_EQ(tie->epochs.back().sample_sequence, 3U);
    EXPECT_TRUE(tie->epochs.front().epoch.contains_incomplete_session);
    EXPECT_EQ(tie->epochs.back().anonymous.window.break_reason, TrendSignalBreak::epoch_start);
}

TEST_F(TrendAnalysisServiceTest, AcceptsLastSignalSlotAndRejectsLateOverflowAtomically) {
    const auto path = directory_ / "capacity.jsonl";
    const evidence::ArtifactManifest manifest{directory_, {path}};
    auto records = read_session("forecast_v1.jsonl");
    records.resize(2);
    records.front()["requested_sample_count"] = 65;
    auto &containers = records.back().at("containers");
    const auto prototype = containers.at(0);
    for (std::size_t i = 1; i < 64; ++i) {
        auto next = prototype;
        next["cgroup_path"] = "/docker/" + std::to_string(i);
        containers.push_back(next);
    }
    std::ofstream out{path};
    out << records.front().dump() << '\n';
    for (std::size_t i = 0; i < 65; ++i) {
        if (i == 64) {
            out.flush();
            const auto full = analyze_trend_signal_manifest(manifest);
            ASSERT_TRUE(full) << full.error().detail;
            EXPECT_EQ(full->epochs.size(), 4096U);
            containers = nlohmann::ordered_json::array({prototype});
        }
        records.back()["sample_sequence"] = i + 1U;
        records.back()["planned_offset_ms"] = std::to_string(i * 5000U);
        out << records.back().dump() << '\n';
    }
    out.close();
    const auto overflow = analyze_trend_signal_manifest(manifest);
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().code, TrendAnalysisErrorCode::analyzer_failed)
        << overflow.error().detail;
    EXPECT_EQ(overflow.error().artifact_path, path);
}

} // namespace
} // namespace memoptima::trends

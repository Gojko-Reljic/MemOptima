#include <memoptima/forecast_evaluation/forecast_evaluation_service.hpp>
#include <memoptima/sampling/evidence_models.hpp>
#include <memoptima/sampling/jsonl_serializer.hpp>
#include <memoptima/sampling/sampling_configuration.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <utility>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <vector>

namespace memoptima::forecast_evaluation {
namespace {

class ForecastEvaluationServiceTest : public testing::Test {
  protected:
    void SetUp() override {
        directory_ = std::filesystem::temp_directory_path() /
                     ("memoptima-forecast-evaluation-" + std::to_string(::getpid()));
        std::filesystem::remove_all(directory_);
        ASSERT_TRUE(std::filesystem::create_directory(directory_));
    }
    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
        EXPECT_FALSE(error) << error.message();
    }
    [[nodiscard]] DockerContainerMemorySnapshot snapshot(std::uint64_t bytes) const {
        const auto id = DockerContainerId::parse(std::string(64U, 'a'));
        EXPECT_TRUE(id.has_value());
        return {
            .container_id = *id,
            .cgroup_path = "/docker/evaluation",
            .memory = {.current_memory = CgroupByteMetric{bytes},
                       .limits = {.high = CgroupMemoryLimitMetric{std::optional<std::uint64_t>{}},
                                  .maximum = CgroupMemoryLimitMetric{4'000U}},
                       .events = {.high = CgroupEventMetric{0U},
                                  .maximum = CgroupEventMetric{0U},
                                  .oom = CgroupEventMetric{0U},
                                  .oom_kill = CgroupEventMetric{0U}},
                       .composition = {.anonymous = CgroupByteMetric{0U},
                                       .file_backed = CgroupByteMetric{0U}},
                       .current_swap = CgroupByteMetric{0U},
                       .pressure = {}}};
    }
    [[nodiscard]] std::filesystem::path write_artifact() const {
        const auto count = sampling::SamplingCount::create(20U);
        const auto interval = sampling::SamplingInterval::create(std::chrono::seconds{10});
        EXPECT_TRUE(count.has_value());
        EXPECT_TRUE(interval.has_value());
        const auto path = directory_ / "evaluation.jsonl";
        std::ofstream output{path};
        EXPECT_TRUE(output.is_open());
        output << *sampling::serialize_session_start(*count, *interval, {}) << '\n';
        for (std::size_t index{}; index < 20U; ++index) {
            const auto sequence = sampling::SamplingCount::create(index + 1U);
            EXPECT_TRUE(sequence.has_value());
            std::vector<sampling::DockerContainerEvidence> containers;
            containers.push_back(
                sampling::DockerContainerEvidence::create(snapshot(100U + 10U * index)));
            const auto sample = sampling::SamplingEvidenceSample::create(
                *sequence, std::chrono::seconds{10} * index,
                std::chrono::system_clock::time_point{} + std::chrono::seconds{10} * index, {},
                std::move(containers), 0U, {});
            output << *sampling::serialize_sample(sample) << '\n';
        }
        output << *sampling::serialize_session_end(sampling::SamplingSessionOutcome::completed, 20U,
                                                   std::chrono::system_clock::time_point{} +
                                                       std::chrono::seconds{200},
                                                   std::nullopt)
               << '\n';
        return path;
    }
    std::filesystem::path directory_;
};

using Records = std::vector<nlohmann::json>;

Records session(int version) {
    std::ifstream input{std::filesystem::path{MEMOPTIMA_EVALUATION_FIXTURES} /
                        ("evaluation_v" + std::to_string(version) + ".jsonl")};
    Records records;
    for (std::string line; std::getline(input, line);)
        records.push_back(nlohmann::json::parse(line));
    return records;
}

void write_session(const std::filesystem::path &path, const Records &records) {
    std::ofstream output{path};
    for (const auto &record : records)
        output << record.dump() << '\n';
    output.close();
    ASSERT_TRUE(output);
}

void expect_same_report(const ForecastEvaluationReport &actual,
                        const ForecastEvaluationReport &expected) {
    EXPECT_EQ(actual.summary.row_count, expected.summary.row_count);
    EXPECT_EQ(actual.summary.status_counts, expected.summary.status_counts);
    EXPECT_EQ(actual.summary.evaluated_epoch_horizon_count,
              expected.summary.evaluated_epoch_horizon_count);
    ASSERT_EQ(actual.rows.size(), expected.rows.size());
    for (std::size_t i = 0; i < actual.rows.size(); ++i) {
        const auto &a = actual.rows[i];
        const auto &b = expected.rows[i];
        EXPECT_EQ(a.identity, b.identity);
        EXPECT_EQ(a.epoch_index, b.epoch_index);
        EXPECT_EQ(a.horizon, b.horizon);
        EXPECT_EQ(a.origin_count, b.origin_count);
        EXPECT_EQ(a.status, b.status);
        EXPECT_EQ(a.underlying_status, b.underlying_status);
        EXPECT_EQ(a.closure_reason, b.closure_reason);
        EXPECT_EQ(a.mean_absolute_error_bytes, b.mean_absolute_error_bytes);
        EXPECT_EQ(a.mean_persistence_absolute_error_bytes, b.mean_persistence_absolute_error_bytes);
        EXPECT_EQ(a.mean_signed_error_bytes, b.mean_signed_error_bytes);
        EXPECT_EQ(a.relative_mean_absolute_error, b.relative_mean_absolute_error);
    }
    ASSERT_EQ(actual.summary.horizons.size(), expected.summary.horizons.size());
    for (std::size_t i = 0; i < actual.summary.horizons.size(); ++i) {
        const auto &a = actual.summary.horizons[i];
        const auto &b = expected.summary.horizons[i];
        EXPECT_EQ(a.horizon, b.horizon);
        EXPECT_EQ(a.contributing_epoch_count, b.contributing_epoch_count);
        EXPECT_EQ(a.persistence_exact_model_exact_count, b.persistence_exact_model_exact_count);
        EXPECT_EQ(a.persistence_exact_model_error_count, b.persistence_exact_model_error_count);
        EXPECT_EQ(a.mean_epoch_absolute_error_bytes, b.mean_epoch_absolute_error_bytes);
        EXPECT_EQ(a.mean_epoch_persistence_absolute_error_bytes,
                  b.mean_epoch_persistence_absolute_error_bytes);
        EXPECT_EQ(a.mean_epoch_signed_error_bytes, b.mean_epoch_signed_error_bytes);
        EXPECT_EQ(a.mean_epoch_relative_absolute_error, b.mean_epoch_relative_absolute_error);
        EXPECT_EQ(a.skill, b.skill);
    }
}

TEST_F(ForecastEvaluationServiceTest, EquivalentSessionsPreserveRowsAndAggregates) {
    const auto early = directory_ / "early.jsonl";
    const auto late = directory_ / "late.jsonl";
    const auto evaluate = [&](int first, int second) {
        write_session(early, session(first));
        auto next = session(second);
        for (auto &record : next)
            for (const auto *key : {"started_at_utc", "captured_at_utc", "ended_at_utc"})
                if (record.contains(key))
                    record[key].get_ref<std::string &>().replace(11, 2, "01");
        write_session(late, next);
        return evaluate_forecast_manifest(
            {.directory = directory_, .artifact_paths = {late, early}});
    };
    const auto baseline = evaluate(1, 1);
    ASSERT_TRUE(baseline) << baseline.error().detail;
    ASSERT_EQ(baseline->summary.evaluated_epoch_horizon_count, 2U);
    ASSERT_FALSE(baseline->rows.empty());
    ASSERT_TRUE(baseline->rows.front().mean_absolute_error_bytes);
    EXPECT_GT(*baseline->rows.front().mean_absolute_error_bytes, 0.0);
    for (const auto &[first, second] : {std::pair{1, 2}, std::pair{2, 1}, std::pair{2, 2}}) {
        const auto report = evaluate(first, second);
        ASSERT_TRUE(report) << report.error().detail;
        expect_same_report(*report, *baseline);
    }
}

TEST_F(ForecastEvaluationServiceTest, DoesNotPairAcrossAdjacentSessions) {
    auto first = session(1);
    auto second = session(2);
    ASSERT_EQ(first.size(), 9U);
    ASSERT_EQ(second.size(), 9U);
    // End the first session at its first eligible origin. The next sample is exactly 1m later.
    first.erase(first.begin() + 4, first.end() - 1);
    first.front()["requested_sample_count"] = 3;
    first.back()["completed_sample_count"] = 3;
    first.back()["ended_at_utc"] = first.at(3).at("captured_at_utc");
    second.erase(second.begin() + 1, second.begin() + 4);
    second.front()["requested_sample_count"] = 4;
    second.front()["started_at_utc"] = second.at(1).at("captured_at_utc");
    for (std::size_t i = 1; i <= 4; ++i) {
        second.at(i)["sample_sequence"] = i;
        second.at(i)["planned_offset_ms"] = std::to_string((i - 1) * 60000U);
    }
    second.back()["completed_sample_count"] = 4;
    const auto early = directory_ / "early.jsonl";
    const auto late = directory_ / "late.jsonl";
    write_session(early, first);
    write_session(late, second);
    const auto report =
        evaluate_forecast_manifest({.directory = directory_, .artifact_paths = {late, early}});
    ASSERT_TRUE(report) << report.error().detail;
    ASSERT_EQ(report->rows.size(), 8U);
    EXPECT_EQ(report->rows.front().status,
              ForecastEvaluationStatus::holdout_observation_unavailable);
    EXPECT_EQ(report->rows.front().origin_count, 0U);
    EXPECT_EQ(report->rows.at(4).origin_count, 1U);
}

TEST_F(ForecastEvaluationServiceTest, CrossVersionOverlapRequiresSamePath) {
    const auto a = directory_ / "a.jsonl";
    const auto b = directory_ / "b.jsonl";
    const evidence::ArtifactManifest manifest{.directory = directory_, .artifact_paths = {a, b}};
    write_session(a, session(1));
    auto other = session(2);
    write_session(b, other);
    const auto overlap = evaluate_forecast_manifest(manifest);
    ASSERT_FALSE(overlap);
    EXPECT_EQ(overlap.error().code, ForecastEvaluationErrorCode::catalog_failed);
    for (auto &record : other)
        if (record.contains("containers"))
            record["containers"][0]["cgroup_path"] = "/docker/other";
    write_session(b, other);
    const auto report = evaluate_forecast_manifest(manifest);
    ASSERT_TRUE(report);
    EXPECT_EQ(report->summary.evaluated_epoch_horizon_count, 2U);
}

void mark_unavailable(nlohmann::json &memory, const std::string &source) {
    memory[source + "_bytes"] = nullptr;
    auto &sources = memory.at("unavailable_sources");
    const nlohmann::json diagnostic{{"source", "memory." + source},
                                    {"code", "read_failed"},
                                    {"detail", "The source file could not be read."}};
    sources.insert(sources.begin(), diagnostic);
}

TEST_F(ForecastEvaluationServiceTest, MaximumDoesNotAffectEvaluation) {
    const auto path = directory_ / "session.jsonl";
    const evidence::ArtifactManifest manifest{.directory = directory_, .artifact_paths = {path}};
    write_session(path, session(1));
    const auto baseline = evaluate_forecast_manifest(manifest);
    ASSERT_TRUE(baseline);
    auto records = session(2);
    records.at(2)["containers"][0]["memory"]["max_bytes"] = "max";
    mark_unavailable(records.at(3)["containers"][0]["memory"], "max");
    records.at(4)["containers"][0]["memory"]["max_bytes"] = "500";
    write_session(path, records);
    const auto report = evaluate_forecast_manifest(manifest);
    ASSERT_TRUE(report) << report.error().detail;
    expect_same_report(*report, *baseline);
}

TEST_F(ForecastEvaluationServiceTest, EarlyClosurePreservesPairsAndIncompleteExclusion) {
    using Reason = ForecastEvaluationClosureReason;
    const auto path = directory_ / "session.jsonl";
    const evidence::ArtifactManifest manifest{.directory = directory_, .artifact_paths = {path}};
    for (const auto reason :
         {Reason::historical_current_memory_unavailable,
          Reason::container_not_observed_continuously, Reason::non_increasing_timestamps}) {
        auto records = session(2);
        auto &last = records.at(7);
        if (reason == Reason::container_not_observed_continuously)
            last["containers"] = nlohmann::json::array();
        else if (reason == Reason::non_increasing_timestamps)
            last["captured_at_utc"] = records.at(6).at("captured_at_utc");
        else
            mark_unavailable(last["containers"][0]["memory"], "current");
        write_session(path, records);
        const auto complete = evaluate_forecast_manifest(manifest);
        ASSERT_TRUE(complete) << complete.error().detail;
        ASSERT_FALSE(complete->rows.empty());
        EXPECT_EQ(complete->rows.front().status, ForecastEvaluationStatus::evaluated);
        EXPECT_EQ(complete->rows.front().closure_reason, reason);
        EXPECT_EQ(complete->rows.front().origin_count, 3U);
        records.pop_back();
        write_session(path, records);
        const auto incomplete = evaluate_forecast_manifest(manifest);
        ASSERT_TRUE(incomplete);
        ASSERT_FALSE(incomplete->rows.empty());
        EXPECT_EQ(incomplete->rows.front().status,
                  ForecastEvaluationStatus::excluded_incomplete_session);
        EXPECT_EQ(incomplete->rows.front().underlying_status, ForecastEvaluationStatus::evaluated);
        EXPECT_EQ(incomplete->rows.front().closure_reason, reason);
        EXPECT_EQ(incomplete->summary.evaluated_epoch_horizon_count, 0U);
    }
    auto records = session(2);
    records.at(7)["containers"][0]["memory"]["current_bytes"] = nullptr;
    records.at(7)["containers"][0]["memory"]["not_exposed_metrics"] = {"memory.current_bytes"};
    write_session(path, records);
    const auto not_exposed = evaluate_forecast_manifest(manifest);
    ASSERT_TRUE(not_exposed) << not_exposed.error().detail;
    ASSERT_FALSE(not_exposed->rows.empty());
    EXPECT_EQ(not_exposed->rows.front().closure_reason,
              Reason::historical_current_memory_unavailable);
}

TEST_F(ForecastEvaluationServiceTest, RejectsMalformedV2DuringCatalogConstruction) {
    const auto path = directory_ / "v2.jsonl";
    std::ofstream{path} << R"({"record_type":"session_start","schema_version":2})" << '\n';
    const auto result =
        evaluate_forecast_manifest({.directory = directory_, .artifact_paths = {path}});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ForecastEvaluationErrorCode::catalog_failed);
    EXPECT_EQ(result.error().artifact_path, path);
}

TEST_F(ForecastEvaluationServiceTest, ReplaysEvidenceIntoRollingOriginHorizonRows) {
    const auto artifact = write_artifact();
    const auto report =
        evaluate_forecast_manifest({.directory = directory_, .artifact_paths = {artifact}});
    ASSERT_TRUE(report.has_value()) << report.error().detail;
    ASSERT_EQ(report->rows.size(), 4U);
    const auto evaluated =
        std::find_if(report->rows.begin(), report->rows.end(), [](const auto &row) {
            return row.horizon == std::chrono::minutes{1} &&
                   row.status == ForecastEvaluationStatus::evaluated;
        });
    ASSERT_NE(evaluated, report->rows.end());
    EXPECT_GE(evaluated->origin_count, 3U);
    EXPECT_DOUBLE_EQ(*evaluated->mean_absolute_error_bytes, 0.0);
}

TEST_F(ForecastEvaluationServiceTest, RejectsArtifactOutsideManifestDirectory) {
    const auto outside_directory =
        directory_.parent_path() / (directory_.filename().string() + "-outside");
    ASSERT_TRUE(std::filesystem::create_directory(outside_directory));
    const auto artifact = outside_directory / "outside.jsonl";

    const auto report =
        evaluate_forecast_manifest({.directory = directory_, .artifact_paths = {artifact}});

    ASSERT_FALSE(report.has_value());
    EXPECT_EQ(report.error().code, ForecastEvaluationErrorCode::catalog_failed);
    EXPECT_EQ(report.error().artifact_path, artifact);

    std::error_code error;
    std::filesystem::remove_all(outside_directory, error);
    EXPECT_FALSE(error) << error.message();
}

} // namespace
} // namespace memoptima::forecast_evaluation

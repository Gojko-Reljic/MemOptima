#include <memoptima/forecast_evaluation/forecast_evaluation_analyzer.hpp>

#include "forecast_evaluation/evaluated_metrics.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <limits>
#include <string>

namespace memoptima::forecast_evaluation {
namespace {
using namespace std::chrono_literals;

[[nodiscard]] Observation observation(std::uint64_t bytes) {
    return {
        .identity = {.container_id = std::string(64U, 'a'), .cgroup_path = "/docker/evaluation"},
        .current_memory_bytes = bytes};
}

void sample(ForecastEvaluationAnalyzer &analyzer, ForecastEvaluationTimePoint time,
            std::uint64_t bytes) {
    ASSERT_TRUE(analyzer.begin_sample({.captured_at = time}).has_value());
    ASSERT_TRUE(analyzer.observe(observation(bytes)).has_value());
    ASSERT_TRUE(analyzer.end_sample().has_value());
}

void unavailable_sample(ForecastEvaluationAnalyzer &analyzer, ForecastEvaluationTimePoint time) {
    ASSERT_TRUE(analyzer.begin_sample({.captured_at = time}).has_value());
    ASSERT_TRUE(analyzer
                    .observe({.identity = {.container_id = std::string(64U, 'a'),
                                           .cgroup_path = "/docker/evaluation"},
                              .current_memory_bytes = std::nullopt})
                    .has_value());
    ASSERT_TRUE(analyzer.end_sample().has_value());
}

void empty_sample(ForecastEvaluationAnalyzer &analyzer, ForecastEvaluationTimePoint time) {
    ASSERT_TRUE(analyzer.begin_sample({.captured_at = time}).has_value());
    ASSERT_TRUE(analyzer.end_sample().has_value());
}

TEST(ForecastEvaluationMetricsTest, RejectsAnIncompleteEvaluatedRow) {
    const ForecastEvaluationRow row{
        .identity = {.container_id = std::string(64U, 'a'), .cgroup_path = "/docker/evaluation"},
        .epoch_index = 1U,
        .horizon = 1min,
        .origin_count = 3U,
        .status = ForecastEvaluationStatus::evaluated,
        .underlying_status = std::nullopt,
        .closure_reason = std::nullopt,
        .mean_absolute_error_bytes = std::nullopt,
        .mean_persistence_absolute_error_bytes = std::nullopt,
        .mean_signed_error_bytes = std::nullopt,
        .relative_mean_absolute_error = std::nullopt};

    const auto result = detail::evaluated_metrics(row);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence);
}

TEST(ForecastEvaluationMetricsTest, IgnoresNonEvaluatedRows) {
    const ForecastEvaluationRow row{
        .identity = {.container_id = std::string(64U, 'a'), .cgroup_path = "/docker/evaluation"},
        .epoch_index = 1U,
        .horizon = 1min,
        .origin_count = 0U,
        .status = ForecastEvaluationStatus::insufficient_origins,
        .underlying_status = std::nullopt,
        .closure_reason = std::nullopt,
        .mean_absolute_error_bytes = std::nullopt,
        .mean_persistence_absolute_error_bytes = std::nullopt,
        .mean_signed_error_bytes = std::nullopt,
        .relative_mean_absolute_error = std::nullopt};

    const auto result = detail::evaluated_metrics(row);

    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->has_value());
}

TEST(ForecastEvaluationAnalyzerTest, EvaluatesRollingOriginsAtTheConfiguredHorizon) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 12U; ++index)
        sample(analyzer, start + 10s * index, 100U + 10U * index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows[0].horizon, 1min);
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::evaluated);
    EXPECT_EQ(report->rows[0].origin_count, 4U);
    EXPECT_DOUBLE_EQ(*report->rows[0].mean_absolute_error_bytes, 0.0);
    EXPECT_FALSE(report->rows[0].closure_reason.has_value());
}

TEST(ForecastEvaluationAnalyzerTest, RetainsEvaluatedPairsWhenIdentityBecomesAbsent) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 12U; ++index)
        sample(analyzer, start + 10s * index, 100U + 10U * index);
    empty_sample(analyzer, start + 120s);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status, ForecastEvaluationStatus::evaluated);
    EXPECT_EQ(report->rows.front().origin_count, 4U);
    EXPECT_EQ(report->rows.front().closure_reason,
              ForecastEvaluationClosureReason::container_not_observed_continuously);
    ASSERT_EQ(report->summary.horizons.size(), 1U);
    EXPECT_EQ(report->summary.horizons.front().contributing_epoch_count, 1U);
}

TEST(ForecastEvaluationAnalyzerTest, SeparatesIncompleteExclusionFromClosureReason) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 12U; ++index)
        sample(analyzer, start + 10s * index, 100U + 10U * index);
    empty_sample(analyzer, start + 120s);
    ASSERT_TRUE(analyzer.end_session({.incomplete = true}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status, ForecastEvaluationStatus::excluded_incomplete_session);
    EXPECT_EQ(report->rows.front().underlying_status, ForecastEvaluationStatus::evaluated);
    EXPECT_EQ(report->rows.front().closure_reason,
              ForecastEvaluationClosureReason::container_not_observed_continuously);
}

TEST(ForecastEvaluationAnalyzerTest, RetainsEvaluatedPairsWhenCurrentMemoryBecomesUnavailable) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 12U; ++index)
        sample(analyzer, start + 10s * index, 100U + 10U * index);
    unavailable_sample(analyzer, start + 120s);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::evaluated);
    EXPECT_EQ(report->rows[0].origin_count, 4U);
    EXPECT_EQ(report->rows[0].closure_reason,
              ForecastEvaluationClosureReason::historical_current_memory_unavailable);
}

TEST(ForecastEvaluationAnalyzerTest, RetainsEvaluatedPairsBeforeNonIncreasingTimestamp) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 12U; ++index)
        sample(analyzer, start + 10s * index, 100U + 10U * index);
    sample(analyzer, start + 110s, 220U);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 2U);
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::evaluated);
    EXPECT_EQ(report->rows[0].origin_count, 4U);
    EXPECT_EQ(report->rows[0].closure_reason,
              ForecastEvaluationClosureReason::non_increasing_timestamps);
    EXPECT_EQ(report->rows[1].status, ForecastEvaluationStatus::insufficient_observations);
}

TEST(ForecastEvaluationAnalyzerTest, ReportsHorizonBelowSamplingIntervalExplicitly) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 120'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 4U; ++index)
        sample(analyzer, start + 2min * index, 100U + index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::horizon_below_sampling_interval);
}

TEST(ForecastEvaluationAnalyzerTest, ReportsAOneMinuteHorizonUnalignedWithFortyFiveSecondCadence) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 45'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 6U; ++index)
        sample(analyzer, start + 45s * index, 100U + index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status,
              ForecastEvaluationStatus::horizon_not_aligned_with_nominal_interval);
}

TEST(ForecastEvaluationAnalyzerTest, ReportsFiveMinuteHorizonUnalignedWithFourMinuteCadence) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 5min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 240'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 6U; ++index)
        sample(analyzer, start + 4min * index, 100U + index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status,
              ForecastEvaluationStatus::horizon_not_aligned_with_nominal_interval);
}

TEST(ForecastEvaluationAnalyzerTest, EvaluatesActualHoldoutsDespiteNominalCadenceMisalignment) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 45'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    const std::array times{0s, 45s, 90s, 150s, 210s, 270s, 330s, 390s};
    for (std::size_t index{}; index < times.size(); ++index)
        sample(analyzer, start + times[index], 100U + 10U * index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status, ForecastEvaluationStatus::evaluated);
    EXPECT_GE(report->rows.front().origin_count, 3U);
}

TEST(ForecastEvaluationAnalyzerTest, DefaultsAnEmptyHorizonConfiguration) {
    ForecastEvaluationAnalyzer analyzer{{}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 1'000U}).has_value());
    sample(analyzer, ForecastEvaluationTimePoint{}, 100U);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ(report->summary.horizons.size(), 4U);
}

TEST(ForecastEvaluationAnalyzerTest, RejectsAnUnrepresentableSamplingInterval) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    const auto result = analyzer.begin_session(
        {.requested_interval_ms = static_cast<std::uint64_t>(
                                      std::numeric_limits<std::chrono::milliseconds::rep>::max()) +
                                  1U});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence);
}

TEST(ForecastEvaluationAnalyzerTest, IncompleteSessionOverridesRowsClosedBeforeSessionEnd) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 3U; ++index)
        sample(analyzer, start + 10s * index, 100U + index);
    ASSERT_TRUE(analyzer.begin_sample({.captured_at = start + 30s}).has_value());
    ASSERT_TRUE(analyzer.end_sample().has_value());
    ASSERT_TRUE(analyzer.end_session({.incomplete = true}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status, ForecastEvaluationStatus::excluded_incomplete_session);
    EXPECT_EQ(report->rows.front().underlying_status,
              ForecastEvaluationStatus::holdout_observation_unavailable);
    EXPECT_EQ(report->rows.front().closure_reason,
              ForecastEvaluationClosureReason::container_not_observed_continuously);
}

TEST(ForecastEvaluationAnalyzerTest, IncompleteSessionOverridesBelowIntervalStatus) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 120'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 4U; ++index)
        sample(analyzer, start + 2min * index, 100U + index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = true}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status, ForecastEvaluationStatus::excluded_incomplete_session);
    EXPECT_EQ(report->rows.front().underlying_status,
              ForecastEvaluationStatus::horizon_below_sampling_interval);
}

TEST(ForecastEvaluationAnalyzerTest, CoalescesConsecutiveUnavailableMemoryObservations) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    unavailable_sample(analyzer, start);
    unavailable_sample(analyzer, start + 10s);
    unavailable_sample(analyzer, start + 20s);
    sample(analyzer, start + 30s, 100U);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 2U);
    EXPECT_EQ(report->rows[0].epoch_index, 1U);
    EXPECT_EQ(report->rows[0].status,
              ForecastEvaluationStatus::historical_current_memory_unavailable);
    EXPECT_FALSE(report->rows[0].underlying_status.has_value());
    EXPECT_EQ(report->rows[1].epoch_index, 2U);
    EXPECT_EQ(report->rows[1].status, ForecastEvaluationStatus::insufficient_observations);
}

TEST(ForecastEvaluationAnalyzerTest, RetainsUnavailableDiagnosticWhenIdentityBecomesAbsent) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    unavailable_sample(analyzer, start);
    empty_sample(analyzer, start + 10s);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status,
              ForecastEvaluationStatus::historical_current_memory_unavailable);
}

TEST(ForecastEvaluationAnalyzerTest, IncompleteSessionPreservesUnavailableUnderlyingStatus) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    unavailable_sample(analyzer, ForecastEvaluationTimePoint{});
    ASSERT_TRUE(analyzer.end_session({.incomplete = true}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows.front().status, ForecastEvaluationStatus::excluded_incomplete_session);
    EXPECT_EQ(report->rows.front().underlying_status,
              ForecastEvaluationStatus::historical_current_memory_unavailable);
}

TEST(ForecastEvaluationAnalyzerTest, KeepsAnEpochLevelRowWhenHistoryIsNotUsable) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 1'000U}).has_value());
    sample(analyzer, ForecastEvaluationTimePoint{}, 100U);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_FALSE(report->rows[0].horizon.has_value());
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::insufficient_observations);
}

TEST(ForecastEvaluationAnalyzerTest, ReportsUnavailableHoldoutForEligibleHistory) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 3U; ++index)
        sample(analyzer, start + 5s * index, 100U + index);
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::holdout_observation_unavailable);
}

TEST(ForecastEvaluationAnalyzerTest, DeterministicallyBoundsRetainedOrigins) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 1'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 400U; ++index) {
        sample(analyzer, start + 1s * index, 1'000U + index);
    }
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 1U);
    EXPECT_EQ(report->rows[0].status, ForecastEvaluationStatus::evaluated);
    EXPECT_LE(report->rows[0].origin_count, 256U);
    EXPECT_EQ(report->rows[0].origin_count, 165U);
}

TEST(ForecastEvaluationAnalyzerTest, PreservesDistinctHoldoutsAcrossMultipleOriginDecimations) {
    ForecastEvaluationAnalyzer analyzer{
        {{.duration = 1s}, {.duration = 2s}, {.duration = 3s}, {.duration = 2s}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 1'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 600U; ++index) {
        sample(analyzer, start + 1s * index, index * index);
    }
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());

    const auto report = analyzer.finish();

    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 3U);
    constexpr std::array expected_origin_counts{148U, 147U, 147U};
    constexpr std::array expected_absolute_errors{20524.222972972973, 20560.0, 20867.0};
    constexpr std::array expected_persistence_errors{609.0, 1212.0, 1821.0};
    constexpr std::array expected_signed_errors{-20524.222972972973, -20560.0, -20867.0};
    constexpr std::array expected_relative_errors{0.019573424313519452, 0.0196075439453125,
                                                  0.019900321960449219};
    for (std::size_t index{}; index < report->rows.size(); ++index) {
        const ForecastEvaluationRow &row = report->rows[index];
        EXPECT_EQ(row.status, ForecastEvaluationStatus::evaluated);
        EXPECT_EQ(row.origin_count, expected_origin_counts[index]);
        ASSERT_TRUE(row.mean_absolute_error_bytes.has_value());
        ASSERT_TRUE(row.mean_persistence_absolute_error_bytes.has_value());
        ASSERT_TRUE(row.mean_signed_error_bytes.has_value());
        ASSERT_TRUE(row.relative_mean_absolute_error.has_value());
        EXPECT_DOUBLE_EQ(*row.mean_absolute_error_bytes, expected_absolute_errors[index]);
        EXPECT_DOUBLE_EQ(*row.mean_persistence_absolute_error_bytes,
                         expected_persistence_errors[index]);
        EXPECT_DOUBLE_EQ(*row.mean_signed_error_bytes, expected_signed_errors[index]);
        EXPECT_DOUBLE_EQ(*row.relative_mean_absolute_error, expected_relative_errors[index]);
    }
}

TEST(ForecastEvaluationAnalyzerTest, AggregatesRelativeErrorAndSkillPerHorizon) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    const auto start = ForecastEvaluationTimePoint{};
    for (std::uint64_t index{}; index < 12U; ++index) {
        sample(analyzer, start + 10s * index, 1'048'576U + 10U * index);
    }
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->summary.horizons.size(), 1U);
    const auto &summary = report->summary.horizons.front();
    EXPECT_EQ(summary.contributing_epoch_count, 1U);
    EXPECT_DOUBLE_EQ(*summary.mean_epoch_absolute_error_bytes, 0.0);
    EXPECT_DOUBLE_EQ(*summary.mean_epoch_relative_absolute_error, 0.0);
    ASSERT_TRUE(summary.skill.has_value());
    EXPECT_GT(*summary.skill, 0.999);
}

TEST(ForecastEvaluationAnalyzerTest, NeverCarriesOriginsAcrossSessionBoundaries) {
    ForecastEvaluationAnalyzer analyzer{{{.duration = 1min}}};
    const auto start = ForecastEvaluationTimePoint{};
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    for (std::uint64_t index{}; index < 10U; ++index) {
        sample(analyzer, start + 10s * index, 100U + 10U * index);
    }
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    ASSERT_TRUE(analyzer.begin_session({.requested_interval_ms = 10'000U}).has_value());
    for (std::uint64_t index{}; index < 10U; ++index) {
        sample(analyzer, start + 2h + 10s * index, 1'000U + 10U * index);
    }
    ASSERT_TRUE(analyzer.end_session({.incomplete = false}).has_value());
    const auto report = analyzer.finish();
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ(report->rows.size(), 2U);
    EXPECT_EQ(report->rows[0].epoch_index, 1U);
    EXPECT_EQ(report->rows[1].epoch_index, 2U);
}
} // namespace
} // namespace memoptima::forecast_evaluation

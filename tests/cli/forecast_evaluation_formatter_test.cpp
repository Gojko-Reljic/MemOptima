#include "cli/forecast_evaluation_formatter.hpp"

#include <gtest/gtest.h>

namespace memoptima::cli {
TEST(ForecastEvaluationFormatter, PrintsExactEmptyEvaluationMessage) {
    EXPECT_EQ(format_forecast_evaluation({}), "No forecast evaluation epochs found in manifest.\n");
}

TEST(ForecastEvaluationFormatter, FormatsHorizonAndAggregatedMetrics) {
    using namespace std::chrono_literals;
    forecast_evaluation::ForecastEvaluationReport report{};
    report.summary.row_count = 1U;
    report.summary.evaluated_epoch_horizon_count = 1U;
    report.summary.status_counts.emplace(forecast_evaluation::ForecastEvaluationStatus::evaluated,
                                         1U);
    report.rows.push_back(
        {.identity = {.container_id = "container", .cgroup_path = "/docker/example"},
         .epoch_index = 1U,
         .horizon = 1min,
         .origin_count = 3U,
         .status = forecast_evaluation::ForecastEvaluationStatus::evaluated,
         .underlying_status = std::nullopt,
         .closure_reason = std::nullopt,
         .mean_absolute_error_bytes = 1024.0,
         .mean_persistence_absolute_error_bytes = 2048.0,
         .mean_signed_error_bytes = -0.0001,
         .relative_mean_absolute_error = 0.001});

    const auto output = format_forecast_evaluation(report);

    EXPECT_NE(output.find("HORIZON"), std::string::npos);
    EXPECT_NE(output.find("ORIGINS"), std::string::npos);
    EXPECT_NE(output.find("UNDERLYING STATUS"), std::string::npos);
    EXPECT_NE(output.find("1m 00s"), std::string::npos);
    EXPECT_NE(output.find("1.00 KiB"), std::string::npos);
    EXPECT_NE(output.find("+0.00 B"), std::string::npos);
    EXPECT_NE(output.find("evaluated"), std::string::npos);
    EXPECT_NE(output.find("N/A"), std::string::npos);
}

TEST(ForecastEvaluationFormatter, DisplaysTheUnderlyingStatusOfAnExcludedRow) {
    forecast_evaluation::ForecastEvaluationReport report{};
    report.rows.push_back(
        {.identity = {.container_id = "container", .cgroup_path = "/docker/example"},
         .epoch_index = 1U,
         .horizon = std::nullopt,
         .origin_count = 0U,
         .status = forecast_evaluation::ForecastEvaluationStatus::excluded_incomplete_session,
         .underlying_status =
             forecast_evaluation::ForecastEvaluationStatus::historical_current_memory_unavailable,
         .closure_reason = std::nullopt,
         .mean_absolute_error_bytes = std::nullopt,
         .mean_persistence_absolute_error_bytes = std::nullopt,
         .mean_signed_error_bytes = std::nullopt,
         .relative_mean_absolute_error = std::nullopt});

    const auto output = format_forecast_evaluation(report);

    EXPECT_NE(output.find("excluded incomplete session"), std::string::npos);
    EXPECT_NE(output.find("historical memory.current unavailable"), std::string::npos);
}

TEST(ForecastEvaluationFormatter, DisplaysClosureReasonIndependentlyOfResultStatus) {
    forecast_evaluation::ForecastEvaluationReport report{};
    report.rows.push_back(
        {.identity = {.container_id = "container", .cgroup_path = "/docker/example"},
         .epoch_index = 1U,
         .horizon = std::chrono::minutes{1},
         .origin_count = 3U,
         .status = forecast_evaluation::ForecastEvaluationStatus::evaluated,
         .underlying_status = std::nullopt,
         .closure_reason = forecast_evaluation::ForecastEvaluationClosureReason::
             historical_current_memory_unavailable,
         .mean_absolute_error_bytes = 1.0,
         .mean_persistence_absolute_error_bytes = 1.0,
         .mean_signed_error_bytes = 0.0,
         .relative_mean_absolute_error = 0.0});

    const auto output = format_forecast_evaluation(report);

    EXPECT_NE(output.find("CLOSURE REASON"), std::string::npos);
    EXPECT_NE(output.find("historical memory.current unavailable"), std::string::npos);
}

TEST(ForecastEvaluationFormatter, DisplaysNominalCadenceAlignmentStatus) {
    forecast_evaluation::ForecastEvaluationReport report{};
    report.rows.push_back(
        {.identity = {.container_id = "container", .cgroup_path = "/docker/example"},
         .epoch_index = 1U,
         .horizon = std::chrono::minutes{1},
         .origin_count = 0U,
         .status = forecast_evaluation::ForecastEvaluationStatus::
             horizon_not_aligned_with_nominal_interval,
         .underlying_status = std::nullopt,
         .closure_reason = std::nullopt,
         .mean_absolute_error_bytes = std::nullopt,
         .mean_persistence_absolute_error_bytes = std::nullopt,
         .mean_signed_error_bytes = std::nullopt,
         .relative_mean_absolute_error = std::nullopt});

    const auto output = format_forecast_evaluation(report);

    EXPECT_NE(output.find("horizon not aligned with nominal interval"), std::string::npos);
}
} // namespace memoptima::cli

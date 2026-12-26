#include "cli/trends_formatter.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace memoptima::cli {
namespace {

trends::TrendEpochResult make_epoch(std::string container_id, std::string cgroup_path) {
    return {
        .identity = {.container_id = std::move(container_id),
                     .cgroup_path = std::move(cgroup_path)},
        .epoch_index = 1U,
        .first_observed_at = trends::TrendTimePoint{},
        .last_observed_at = trends::TrendTimePoint{},
        .observation_count = 12U,
        .observation_window_ms = 60'000U,
        .largest_gap_ms = 5'000U,
        .quality = trends::TrendEvidenceQuality::continuous,
        .contains_incomplete_session = false,
        .termination_reason = std::nullopt,
        .current_memory = {.first_bytes = 100U,
                           .last_bytes = 200U,
                           .rate_status = trends::TrendRateStatus::available,
                           .growth_bytes_per_second = 1'310'720.0},
        .maximum_memory = {.kind = trends::TrendMemoryMaximumKind::finite, .bytes = 10'000'000U},
        .time_to_limit = {.status = trends::TrendTimeToLimitStatus::available,
                          .estimated_duration_ms = 860'000U}};
}

trends::TrendAnalysis make_analysis(std::vector<trends::TrendEpochResult> epochs) {
    return {.summary = {}, .epochs = std::move(epochs)};
}

std::vector<std::string> lines(std::string_view value) {
    std::vector<std::string> result;
    std::size_t position{};
    while (position < value.size()) {
        const auto end = value.find('\n', position);
        if (end == std::string_view::npos)
            break;
        result.emplace_back(value.substr(position, end - position));
        position = end + 1U;
    }
    return result;
}

TEST(TrendsFormatter, PrintsExactEmptyAnalysisMessage) {
    EXPECT_EQ(format_trend_analysis(make_analysis({})),
              "No container observation epochs found in manifest.\n");
}

TEST(TrendsFormatter, FormatsAllColumnsWithoutTrailingWhitespace) {
    const auto output = format_trend_analysis(
        make_analysis({make_epoch("a1b2c3d4e5f6deadbeef", "/sys/fs/cgroup/docker/a1b2c3d4e5f6")}));

    EXPECT_NE(output.find("CONTAINER ID"), std::string::npos);
    EXPECT_NE(output.find("CGROUP PATH"), std::string::npos);
    EXPECT_NE(output.find("EPOCH"), std::string::npos);
    EXPECT_NE(output.find("SAMPLES"), std::string::npos);
    EXPECT_NE(output.find("WINDOW"), std::string::npos);
    EXPECT_NE(output.find("QUALITY"), std::string::npos);
    EXPECT_NE(output.find("RATE"), std::string::npos);
    EXPECT_NE(output.find("TIME TO LIMIT"), std::string::npos);
    EXPECT_NE(output.find("STATUS"), std::string::npos);
    EXPECT_NE(output.find("a1b2c3d4e5f6"), std::string::npos);
    EXPECT_NE(output.find("1m 00s"), std::string::npos);
    EXPECT_NE(output.find("continuous"), std::string::npos);
    EXPECT_NE(output.find("+1.25 MiB/s"), std::string::npos);
    EXPECT_NE(output.find("14m 20s"), std::string::npos);
    EXPECT_NE(output.find("available"), std::string::npos);

    for (const auto &line : lines(output))
        EXPECT_FALSE(line.ends_with(' '));
}

TEST(TrendsFormatter, EscapesArtifactDerivedCgroupPathControls) {
    std::string path = "/safe\\path\nrow";
    path += '\x1B';
    const auto output = format_trend_analysis(make_analysis({make_epoch("container", path)}));

    EXPECT_NE(output.find("/safe\\\\path\\nrow\\x1B"), std::string::npos);
    EXPECT_EQ(output.find(path), std::string::npos);
    EXPECT_EQ(lines(output).size(), 2U);
}

TEST(TrendsFormatter, PreservesEpochOrderAndExpandsDockerPrefixesForDistinctIds) {
    auto first = make_epoch("aaaaaaaaaaaa111111111111", "/first");
    first.epoch_index = 3U;
    auto second = make_epoch("aaaaaaaaaaaa222222222222", "/second");
    second.epoch_index = 1U;

    const auto output = format_trend_analysis(make_analysis({first, second}));

    EXPECT_NE(output.find("aaaaaaaaaaaa1"), std::string::npos);
    EXPECT_NE(output.find("aaaaaaaaaaaa2"), std::string::npos);
    EXPECT_LT(output.find("/first"), output.find("/second"));
}

TEST(TrendsFormatter, FormatsRateUnitsAndNormalizesNegativeZero) {
    auto epoch = make_epoch("rate-container", "/rate");
    epoch.current_memory.growth_bytes_per_second = -0.0001;

    const auto output = format_trend_analysis(make_analysis({epoch}));

    EXPECT_NE(output.find("+0.00 B/s"), std::string::npos);
    EXPECT_EQ(output.find("-0.00 B/s"), std::string::npos);
}

TEST(TrendsFormatter, DoesNotNarrowAnUnrepresentableObservationWindow) {
    auto epoch = make_epoch("large-window", "/large-window");
    epoch.observation_window_ms = std::numeric_limits<std::uint64_t>::max();
    epoch.time_to_limit.estimated_duration_ms = std::nullopt;

    const auto output = format_trend_analysis(make_analysis({epoch}));
    const auto output_lines = lines(output);

    ASSERT_EQ(output_lines.size(), 2U);
    const auto window_column = output_lines.front().find("WINDOW");
    ASSERT_NE(window_column, std::string::npos);
    EXPECT_EQ(output_lines[1].substr(window_column, std::string{"WINDOW"}.size()), "   N/A");
}

TEST(TrendsFormatter, FormatsEvidenceQualityAndUnavailableStatuses) {
    struct Case {
        trends::TrendEvidenceQuality quality;
        bool incomplete;
        trends::TrendTimeToLimitStatus status;
        trends::TrendRateStatus rate_status;
        std::string_view expected_quality;
        std::string_view expected_status;
    };
    const std::vector<Case> cases{
        {trends::TrendEvidenceQuality::continuous, false,
         trends::TrendTimeToLimitStatus::rate_unavailable,
         trends::TrendRateStatus::insufficient_observations, "continuous",
         "insufficient observations"},
        {trends::TrendEvidenceQuality::sparse, false,
         trends::TrendTimeToLimitStatus::rate_unavailable,
         trends::TrendRateStatus::insufficient_duration, "sparse",
         "insufficient observation window"},
        {trends::TrendEvidenceQuality::continuous, true,
         trends::TrendTimeToLimitStatus::non_positive_growth, trends::TrendRateStatus::available,
         "continuous (incomplete)", "non-positive growth"},
        {trends::TrendEvidenceQuality::sparse, true,
         trends::TrendTimeToLimitStatus::sparse_evidence, trends::TrendRateStatus::available,
         "sparse (incomplete)", "sparse evidence"},
        {trends::TrendEvidenceQuality::continuous, false,
         trends::TrendTimeToLimitStatus::unlimited_maximum, trends::TrendRateStatus::available,
         "continuous", "unlimited memory.max"},
        {trends::TrendEvidenceQuality::continuous, false,
         trends::TrendTimeToLimitStatus::unavailable_maximum, trends::TrendRateStatus::available,
         "continuous", "unavailable memory.max"},
        {trends::TrendEvidenceQuality::continuous, false,
         trends::TrendTimeToLimitStatus::already_at_or_above_maximum,
         trends::TrendRateStatus::available, "continuous", "at or above memory.max"},
        {trends::TrendEvidenceQuality::continuous, false,
         trends::TrendTimeToLimitStatus::duration_out_of_range, trends::TrendRateStatus::available,
         "continuous", "estimate out of range"}};

    for (const auto &test_case : cases) {
        auto epoch = make_epoch("container-" + std::string{test_case.expected_status}, "/test");
        epoch.quality = test_case.quality;
        epoch.contains_incomplete_session = test_case.incomplete;
        epoch.current_memory.rate_status = test_case.rate_status;
        if (test_case.rate_status != trends::TrendRateStatus::available)
            epoch.current_memory.growth_bytes_per_second = std::nullopt;
        epoch.time_to_limit.status = test_case.status;
        epoch.time_to_limit.estimated_duration_ms = std::nullopt;

        const auto output = format_trend_analysis(make_analysis({std::move(epoch)}));
        EXPECT_NE(output.find(test_case.expected_quality), std::string::npos);
        EXPECT_NE(output.find(test_case.expected_status), std::string::npos);
        EXPECT_NE(output.find("N/A"), std::string::npos);
    }
}

TEST(TrendsFormatter, ReusesTablePrefixesAndPreservesEscapedPathSuffixes) {
    trends::TrendSignalAnalysis report{};
    for (std::size_t i = 0; i < 3; ++i) {
        auto &row = report.epochs.emplace_back();
        row.epoch = make_epoch("aaaaaaaaaaaa" + std::to_string(i), "/x\n" + std::string(i, ' '));
        row.sample_sequence = 12;
    }
    std::ostringstream out;
    write_trend_signal_report(out, report);
    const auto text = out.str();
    for (std::size_t i = 0; i < 3; ++i) {
        const auto id = "aaaaaaaaaaaa" + std::to_string(i);
        EXPECT_NE(text.find("\n" + id + "  "), std::string::npos);
        EXPECT_NE(text.find("row=" + std::to_string(i + 1) + " id=" + id +
                            " epoch=1 session=1 sample=12\npath=/x\\n" + std::string(i, ' ') +
                            "\n"),
                  std::string::npos);
    }
    for (const auto &line : lines(text)) {
        if (!line.starts_with("path=")) {
            EXPECT_FALSE(line.ends_with(' '));
        }
    }
}

TEST(TrendsFormatter, KeepsIndependentStatusesAndRoundsStallTiesToEven) {
    using Status = trends::TrendSignalStatus;
    trends::TrendSignalAnalysis report{};
    auto &row = report.epochs.emplace_back();
    row.epoch = make_epoch("aaaaaaaaaaaa", "/test");
    const auto at = trends::TrendTimePoint{std::chrono::milliseconds{123}};
    const trends::TrendSignalWindow pair{2, at, at + std::chrono::seconds{1}, 1000,
                                         trends::TrendSignalBreak::none};
    row.psi_some = {pair, Status::available, 1250, 0.125};
    row.psi_full = {pair, Status::available, 3750, 0.375};
    row.anonymous = {
        {3, at, at + std::chrono::seconds{10}, 10000, trends::TrendSignalBreak::sparse_gap},
        Status::available,
        -1024.0,
        Status::numeric_out_of_range,
        std::nullopt};
    row.refault_file = {pair, Status::counter_reset, std::nullopt};
    row.major_faults = {pair, Status::available, std::numeric_limits<std::uint64_t>::max()};
    std::ostringstream out;
    write_trend_signal_report(out, report);
    const auto text = out.str();
    for (const auto *expected :
         {"anonymous rate=-1.00 KiB/s status=available matched_current=N/A "
          "current_status=numeric_out_of_range\n",
          "psi_some delta_us=1250 stall=0.12% status=available\n",
          "psi_full delta_us=3750 stall=0.38% status=available\n",
          "refault_file delta_count=N/A status=counter_reset\n  n=2 first=1970-01-01T00:00:00.123Z "
          "last=1970-01-01T00:00:01.123Z elapsed_ms=1000 break=none\n",
          "major_faults delta_count=18446744073709551615 status=available\n"}) {
        EXPECT_NE(text.find(expected), std::string::npos) << expected;
    }
}

} // namespace
} // namespace memoptima::cli

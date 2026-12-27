#include "cli/evidence_forecast_json.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <bit>
#include <limits>
#include <sstream>
#include <type_traits>
#include <utility>

namespace memoptima::cli {
namespace {
using Status = forecast::EvidenceForecastStatus;
using Summary = forecast::EvidenceForecastSummary;
using Milliseconds = std::chrono::milliseconds;

Summary eligible() {
    return {
        "f", false, 3, {{std::string(64, 'a'), 3, Status::available, 20.0, Milliseconds{5000}}}};
}

void expect_invalid(const Summary &summary) {
    std::ostringstream out;
    EXPECT_EQ(write_evidence_forecast_json(out, summary), std::unexpected(JsonError::encoding));
    EXPECT_TRUE(out.str().empty());
}

TEST(EvidenceForecastJson, MapsAllUnavailableStatusesWithoutInventingMetrics) {
    constexpr std::pair<Status, std::string_view> cases[]{
        {Status::not_applicable_unlimited_memory_max, "not_applicable_unlimited_memory_max"},
        {Status::unavailable_container_not_observed_continuously,
         "unavailable_container_not_observed_continuously"},
        {Status::unavailable_current_memory, "unavailable_current_memory"},
        {Status::unavailable_memory_max, "unavailable_memory_max"},
        {Status::unavailable_invalid_timestamp, "unavailable_invalid_timestamp"},
        {Status::unavailable_insufficient_observations, "unavailable_insufficient_observations"},
        {Status::unavailable_insufficient_observation_window,
         "unavailable_insufficient_observation_window"},
        {Status::unavailable_non_increasing_timestamps, "unavailable_non_increasing_timestamps"},
        {Status::unavailable_unstable_memory_max, "unavailable_unstable_memory_max"},
        {Status::unavailable_already_at_or_above_memory_max,
         "unavailable_already_at_or_above_memory_max"},
        {Status::unavailable_non_positive_growth, "unavailable_non_positive_growth"},
        {Status::unavailable_time_to_limit_out_of_range, "unavailable_time_to_limit_out_of_range"},
        {Status::unavailable_numeric_result, "unavailable_numeric_result"},
    };
    for (const auto &[status, token] : cases) {
        auto summary = eligible();
        auto &row = summary.containers.front();
        row.status = status;
        row.growth_bytes_per_second.reset();
        row.estimated_time_to_memory_max.reset();
        if (status == Status::unavailable_container_not_observed_continuously) {
            --row.observed_sample_count;
        }
        std::ostringstream out;
        ASSERT_TRUE(write_evidence_forecast_json(out, summary)) << token;
        const auto actual = nlohmann::json::parse(out.str()).at("data").at("containers").at(0);
        EXPECT_EQ(actual.at("status").get<std::string>(), token);
        EXPECT_TRUE(actual.at("growth_bytes_per_second").is_null());
        EXPECT_TRUE(actual.at("estimated_time_to_memory_max_ms").is_null());
    }
}

TEST(EvidenceForecastJson, PreservesExactDurationAndIncompleteAvailableRows) {
    for (const auto value : {0LL, 9007199254740991LL, 9007199254740992LL, 9223372036854775807LL}) {
        auto summary = eligible();
        summary.incomplete = true;
        summary.containers.front().estimated_time_to_memory_max = Milliseconds{value};
        std::ostringstream out;
        ASSERT_TRUE(write_evidence_forecast_json(out, summary));
        const auto data = nlohmann::json::parse(out.str()).at("data");
        EXPECT_TRUE(data.at("incomplete").get<bool>());
        const auto &row = data.at("containers").at(0);
        EXPECT_EQ(row.at("estimated_time_to_memory_max_ms").get<std::string>(),
                  std::to_string(value));
        EXPECT_EQ(row.at("growth_bytes_per_second").get<double>(), 20);
    }
}

TEST(EvidenceForecastJson, RejectsInvalidStatesAndMetricsBeforeOutput) {
    for (const double rate : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                              std::numeric_limits<double>::quiet_NaN()}) {
        auto summary = eligible();
        summary.containers.front().growth_bytes_per_second = rate;
        expect_invalid(summary);
    }
    auto summary = eligible();
    auto &row = summary.containers.front();
    row.estimated_time_to_memory_max = Milliseconds{-1};
    expect_invalid(summary);
    row.estimated_time_to_memory_max.reset();
    expect_invalid(summary);
    row.growth_bytes_per_second.reset();
    expect_invalid(summary);
    row.estimated_time_to_memory_max = Milliseconds{0};
    expect_invalid(summary);
    row.status = Status::unavailable_numeric_result;
    expect_invalid(summary);
    row.estimated_time_to_memory_max.reset();
    row.growth_bytes_per_second = 1.0;
    expect_invalid(summary);
    row.growth_bytes_per_second.reset();
    // Inject an unrecognized status representation into an otherwise valid row.
    row.status = std::bit_cast<Status>(std::underlying_type_t<Status>{99});
    expect_invalid(summary);
}

TEST(EvidenceForecastJson, EnforcesCountsAndDiscontinuity) {
    auto summary = eligible();
    auto &row = summary.containers.front();
    for (auto count : {0U, 2U, 4U}) {
        row.observed_sample_count = count;
        expect_invalid(summary);
    }
    summary.sample_count = row.observed_sample_count = 2;
    expect_invalid(summary);
    row.growth_bytes_per_second.reset();
    row.estimated_time_to_memory_max.reset();
    row.status = Status::unavailable_container_not_observed_continuously;
    expect_invalid(summary);
    row.observed_sample_count = 0;
    expect_invalid(summary);
    summary.sample_count = 0;
    expect_invalid(summary);
}

TEST(EvidenceForecastJson, RejectsMalformedDuplicateAndDescendingIds) {
    auto summary = eligible();
    summary.containers.push_back(summary.containers.front());
    for (const auto &id : {std::string(64, 'a'), std::string(64, '0'), std::string(64, 'B'),
                           std::string(64, 'g'), std::string(63, 'b'), std::string(65, 'b')}) {
        summary.containers.back().container_id = id;
        expect_invalid(summary);
    }
}

TEST(EvidenceForecastJson, ChecksRawPathBytesAndInclusiveEncodedLimit) {
    static_assert(kForecastMaxRows == 2840586);
    static_assert(kForecastJsonLimit == 727214847);
    Summary summary{std::string(4095, '\n'), true, 0, {}};
    std::ostringstream out;
    const auto size = write_evidence_forecast_json(out, summary);
    ASSERT_TRUE(size);
    EXPECT_EQ(*size, out.str().size());
    EXPECT_LE(*size, 24831U);
    std::ostringstream exact;
    EXPECT_EQ(write_evidence_forecast_json(exact, summary, *size), size);
    EXPECT_EQ(out.str(), exact.str());
    std::ostringstream short_out;
    EXPECT_EQ(write_evidence_forecast_json(short_out, summary, *size - 1),
              std::unexpected(JsonError::size_limit));
    EXPECT_TRUE(short_out.str().empty());
    for (const auto &path : {std::string{}, std::string("f\0x", 3), std::string(4096, 'x')}) {
        summary.artifact_path = path;
        expect_invalid(summary);
    }
}
} // namespace
} // namespace memoptima::cli

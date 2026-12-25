#include "trends/trend_signal_storage.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <limits>

namespace memoptima::trends {
namespace {
using namespace std::chrono_literals;
using Break = TrendSignalBreak;
using Status = TrendSignalStatus;
using detail::MissingSignal;
using detail::TrendSignalInput;
using detail::TrendSignalState;

TrendSignalInput readings(std::uint64_t value) {
    TrendSignalInput input{};
    input.anonymous = value;
    input.file_backed = std::numeric_limits<std::uint64_t>::max() - value;
    input.swap = 0U;
    return input;
}

void expect_missing(const TrendGaugeResult &result, Status status, Break reason) {
    EXPECT_EQ(result.status, status);
    EXPECT_EQ(result.current_status, status);
    EXPECT_FALSE(result.bytes_per_second);
    EXPECT_FALSE(result.current_bytes_per_second);
    EXPECT_EQ(result.window.observation_count, 0U);
    EXPECT_EQ(result.window.break_reason, reason);
    EXPECT_FALSE(result.window.first_at);
    EXPECT_FALSE(result.window.last_at);
    EXPECT_EQ(result.window.elapsed_ms, 0U);
}

TEST(TrendSignalTest, FitsCenteredSignedAndZeroRatesOnActualCaptureTimes) {
    TrendSignalState state{};
    std::uint32_t sequence = 0;
    for (const auto seconds : {0U, 1U, 10U}) {
        ++sequence;
        state.add_signals({{}, 0U, sequence == 1, false},
                          {0, sequence, sequence, TrendTimePoint{} + std::chrono::seconds{seconds}},
                          std::numeric_limits<std::uint64_t>::max() - std::uint64_t{seconds} * 2U,
                          readings(seconds));
    }
    const auto anon = state.anonymous.finish();
    EXPECT_EQ(anon.window.observation_count, 3U);
    EXPECT_EQ(anon.window.elapsed_ms, 10000U);
    EXPECT_EQ(anon.window.break_reason, Break::epoch_start);
    EXPECT_EQ(anon.status, Status::available);
    EXPECT_EQ(anon.current_status, Status::available);
    EXPECT_EQ(anon.bytes_per_second, 1.0);
    EXPECT_EQ(anon.current_bytes_per_second, -2.0);
    EXPECT_EQ(state.file_backed.finish().bytes_per_second, -1.0);
    EXPECT_EQ(state.swap.finish().bytes_per_second, 0.0);
}

TEST(TrendSignalTest, DropsStaleRatesAndRestartsOnlyTheMissingMatchedFit) {
    TrendSignalState state{};
    for (std::uint32_t i = 0; i < 7; ++i) {
        auto input = readings(std::uint64_t{i} * 5U);
        if (i == 3) {
            input.swap = MissingSignal::not_exposed;
        }
        state.add_signals({{}, 0U, i == 0, false}, {0, i, i + 1, TrendTimePoint{} + 5s * i},
                          i < 4 ? 1000U : std::uint64_t{i} * 10U, input);
        if (i == 3) {
            expect_missing(state.swap.finish(), Status::not_exposed, Break::not_exposed);
        }
        if (i == 4) {
            const auto one = state.swap.finish();
            EXPECT_EQ(one.window.observation_count, 1U);
            EXPECT_EQ(one.window.first_at, one.window.last_at);
            EXPECT_EQ(one.window.elapsed_ms, 0U);
            EXPECT_EQ(one.status, Status::insufficient_observations);
            EXPECT_EQ(one.current_status, one.status);
            EXPECT_FALSE(one.current_bytes_per_second);
        }
    }
    const auto result = state.swap.finish();
    EXPECT_EQ(result.window.first_at, TrendTimePoint{} + 20s);
    EXPECT_EQ(result.window.last_at, TrendTimePoint{} + 30s);
    EXPECT_EQ(result.window.break_reason, Break::not_exposed);
    EXPECT_EQ(result.current_bytes_per_second, 2.0);
    EXPECT_EQ(result.bytes_per_second, 0.0);
    EXPECT_EQ(state.anonymous.finish().window.observation_count, 7U);
    EXPECT_EQ(state.file_backed.finish().window.observation_count, 7U);
    EXPECT_NE(state.anonymous.finish().current_bytes_per_second, result.current_bytes_per_second);
}

TEST(TrendSignalTest, PrioritizesEndpointMissingStateThenSessionAbsenceSequenceAndSparseGap) {
    TrendSignalState state{};
    auto input = readings(1);
    input.anonymous = MissingSignal::unavailable;
    input.file_backed = MissingSignal::not_exposed;
    state.add_signals({{}, 0U, true, false}, {0, 0, 1, {}}, 0, input);
    expect_missing(state.anonymous.finish(), Status::unavailable, Break::unavailable);
    expect_missing(state.file_backed.finish(), Status::not_exposed, Break::not_exposed);
    state.add_signals({{}, 0U, false, true}, {1, 0, 1, TrendTimePoint{} + 1s}, 1, {});
    expect_missing(state.swap.finish(), Status::absent_in_v1, Break::absent_in_v1);
    const auto check = [&](detail::TrendSamplePosition position, Break reason) {
        state.add_signals({{}, 0U, false, true}, position, 2, readings(2));
        const auto result = state.anonymous.finish();
        EXPECT_EQ(result.window.observation_count, 1U);
        EXPECT_EQ(result.window.break_reason, reason);
        EXPECT_EQ(result.window.first_at, position.captured_at);
    };
    check({2, 0, 1, TrendTimePoint{} + 2s}, Break::session_change);
    check({2, 2, 3, TrendTimePoint{} + 3s}, Break::identity_absent);
    check({2, 3, 5, TrendTimePoint{} + 4s}, Break::sequence_gap);
    check({2, 4, 6, TrendTimePoint{} + 5s}, Break::sparse_gap);
    check({3, 0, 1, TrendTimePoint{} + 6s}, Break::session_change);
}

TEST(TrendSignalTest, DistinguishesShortSupportAndFitsAllPointsInsteadOfEndpoints) {
    TrendSignalState state{};
    std::uint32_t sequence = 0;
    for (const auto offset : {0ms, 2500ms, 9999ms, 10000ms}) {
        ++sequence;
        state.add_signals({{}, 0U, sequence == 1, false},
                          {0, sequence, sequence, TrendTimePoint{} + offset}, 1,
                          readings(sequence == 2 ? 100U : 0U));
        if (sequence == 3) {
            const auto result = state.anonymous.finish();
            EXPECT_EQ(result.status, Status::insufficient_duration);
            EXPECT_EQ(result.current_status, result.status);
            EXPECT_EQ(result.window.elapsed_ms, 9999U);
            EXPECT_FALSE(result.bytes_per_second);
            EXPECT_FALSE(result.current_bytes_per_second);
        }
    }
    const auto result = state.anonymous.finish();
    ASSERT_TRUE(result.bytes_per_second);
    EXPECT_LT(*result.bytes_per_second, 0.0);
    EXPECT_EQ(result.current_bytes_per_second, 0.0);
}

TEST(TrendSignalTest, UsesAnalyzerTransitionsWithoutMovingClosedEndpointsOrSplittingLegacyEpochs) {
    TrendAnalyzer analyzer;
    ASSERT_TRUE(analyzer.begin_session({TrendTimePoint{}, 5000}));
    TrendObservation item{{"id", "/a"}, 10, {TrendMemoryMaximumKind::unlimited, 0}};
    TrendSignalState state{};
    std::uint32_t sequence = 0;
    for (const auto offset : {0s, 11s, 16s, 21s, 26s}) {
        ++sequence;
        const auto at = TrendTimePoint{} + offset;
        ASSERT_TRUE(analyzer.begin_sample({at}));
        if (offset == 26s) {
            item.current_memory_bytes.reset();
        }
        const auto transition = detail::TrendReplayAccess::observe(analyzer, item);
        ASSERT_TRUE(transition);
        state.add_signals(*transition, {0, sequence, sequence, at},
                          item.current_memory_bytes.value_or(0), readings(sequence));
        ASSERT_TRUE(analyzer.end_sample());
    }
    ASSERT_TRUE(analyzer.end_session({false}));
    const auto legacy = analyzer.finish();
    ASSERT_TRUE(legacy);
    ASSERT_EQ(legacy->epochs.size(), 1U);
    EXPECT_EQ(legacy->epochs.front().observation_count, 4U);
    EXPECT_EQ(legacy->epochs.front().quality, TrendEvidenceQuality::sparse);
    EXPECT_EQ(state.endpoint.sample_sequence, 4U);
    const auto result = state.anonymous.finish();
    EXPECT_EQ(result.window.break_reason, Break::sparse_gap);
    EXPECT_EQ(result.window.observation_count, 3U);
    EXPECT_EQ(result.window.last_at, TrendTimePoint{} + 21s);
    EXPECT_EQ(result.bytes_per_second, 0.2);
}
} // namespace
} // namespace memoptima::trends

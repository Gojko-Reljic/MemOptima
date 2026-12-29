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

TrendSignalInput totals(std::uint64_t value) {
    TrendSignalInput input{};
    input.psi_some_us = value;
    input.psi_full_us = value;
    input.refault_anon = value;
    input.refault_file = value;
    input.major_faults = value;
    return input;
}

void observe(TrendSignalState &state, std::uint32_t sequence, std::chrono::milliseconds offset,
             const TrendSignalInput &input, std::uint64_t current = 0U) {
    state.add_signals({{}, 0U, sequence == 1U, false},
                      {0U, sequence, sequence, TrendTimePoint{} + offset}, current, input);
}

void expect_no_pressure(const TrendPressureResult &result, Status status) {
    EXPECT_EQ(result.status, status);
    EXPECT_FALSE(result.delta_us);
    EXPECT_FALSE(result.stall_percent);
}

TEST(TrendSignalTest, FitsShmemAndMatchedCurrentOnlyAfterTheLastMissingValue) {
    TrendSignalState state{};
    auto input = totals(0);
    input.shmem = MissingSignal::unavailable;
    observe(state, 1, 0s, input, 9000);
    EXPECT_EQ(state.shmem.finish().status, Status::unavailable);
    for (std::uint32_t i = 0; i < 3; ++i) {
        input.shmem = std::uint64_t{30} - i;
        observe(state, 2 + i, 5s + 5s * i, input, std::uint64_t{i} * 10U);
    }
    const auto fit = state.shmem.finish();
    EXPECT_EQ(fit.window.break_reason, Break::unavailable);
    EXPECT_EQ(fit.window.observation_count, 3U);
    EXPECT_EQ(fit.window.first_at, TrendTimePoint{} + 5s);
    EXPECT_EQ(fit.bytes_per_second, -0.2);
    EXPECT_EQ(fit.current_bytes_per_second, 2.0);
}

TEST(TrendSignalTest, UsesOnlyLastPairAndRecoversFromIndependentResets) {
    TrendSignalState state{};
    observe(state, 1, 0s, totals(0));
    observe(state, 2, 5s, totals(900));
    auto input = totals(100);
    input.psi_some_us = 250900U;
    input.refault_file = 903U;
    input.major_faults = 910U;
    observe(state, 3, 10s, input);
    const auto some = state.psi_some.finish_pressure();
    EXPECT_EQ(some.status, Status::available);
    EXPECT_EQ(some.delta_us, 250000U);
    EXPECT_EQ(some.stall_percent, 5.0);
    const auto full = state.psi_full.finish_pressure();
    expect_no_pressure(full, Status::counter_reset);
    EXPECT_EQ(full.window.observation_count, 2U);
    EXPECT_EQ(full.window.first_at, TrendTimePoint{} + 5s);
    EXPECT_EQ(full.window.last_at, TrendTimePoint{} + 10s);
    EXPECT_EQ(full.window.elapsed_ms, 5000U);
    EXPECT_EQ(full.window.break_reason, Break::none);
    EXPECT_EQ(state.refault_anon.finish().status, Status::counter_reset);
    EXPECT_FALSE(state.refault_anon.finish().delta_count);
    EXPECT_EQ(state.refault_file.finish().delta_count, 3U);
    EXPECT_EQ(state.major_faults.finish().delta_count, 10U);
    observe(state, 4, 11s, input);
    EXPECT_EQ(state.refault_anon.finish().delta_count, 0U);
    const auto recovered = state.psi_full.finish_pressure();
    EXPECT_EQ(recovered.status, Status::available);
    EXPECT_EQ(recovered.delta_us, 0U);
    EXPECT_EQ(recovered.stall_percent, 0.0);
    EXPECT_EQ(recovered.window.first_at, TrendTimePoint{} + 10s);
}

TEST(TrendSignalTest, MissingCountersDiscardHistoryWithoutAffectingSiblings) {
    TrendSignalState state{};
    observe(state, 1, 0s, totals(0));
    observe(state, 2, 1s, totals(1));
    auto missing = totals(2);
    missing.psi_some_us = MissingSignal::not_exposed;
    missing.refault_file = MissingSignal::unavailable;
    observe(state, 3, 2s, missing);
    const auto some = state.psi_some.finish_pressure();
    expect_no_pressure(some, Status::not_exposed);
    EXPECT_EQ(some.window.observation_count, 0U);
    EXPECT_FALSE(some.window.first_at);
    EXPECT_FALSE(some.window.last_at);
    EXPECT_EQ(state.refault_file.finish().status, Status::unavailable);
    EXPECT_EQ(state.psi_full.finish_pressure().delta_us, 1U);
    observe(state, 4, 3s, totals(3));
    const auto baseline = state.psi_some.finish_pressure();
    expect_no_pressure(baseline, Status::insufficient_observations);
    EXPECT_EQ(baseline.window.break_reason, Break::not_exposed);
    EXPECT_EQ(baseline.window.first_at, baseline.window.last_at);
    EXPECT_EQ(state.refault_file.finish().window.break_reason, Break::unavailable);
    EXPECT_FALSE(state.refault_file.finish().delta_count);
    observe(state, 5, 4s, totals(8));
    EXPECT_EQ(state.psi_some.finish_pressure().delta_us, 5U);
    EXPECT_EQ(state.refault_file.finish().delta_count, 5U);
    state.add_signals({{}, 0U, false, false}, {1, 0, 1, TrendTimePoint{} + 5s}, 0, {});
    expect_no_pressure(state.psi_full.finish_pressure(), Status::absent_in_v1);
    EXPECT_EQ(state.major_faults.finish().status, Status::absent_in_v1);
}

TEST(TrendSignalTest, RestartsCounterBaselinesAtEveryContinuityBoundary) {
    TrendSignalState state{};
    const auto check = [&](detail::TrendSamplePosition position, Break reason) {
        state.add_signals({{}, 0U, reason == Break::epoch_start, reason == Break::sparse_gap},
                          position, 0, totals(7));
        const auto count = state.major_faults.finish();
        EXPECT_EQ(count.window.observation_count, 1U);
        EXPECT_EQ(count.window.first_at, position.captured_at);
        EXPECT_EQ(count.window.break_reason, reason);
        EXPECT_EQ(count.status, Status::insufficient_observations);
        EXPECT_FALSE(count.delta_count);
        expect_no_pressure(state.psi_some.finish_pressure(), Status::insufficient_observations);
    };
    check({0, 0, 1, {}}, Break::epoch_start);
    check({0, 2, 3, TrendTimePoint{} + 2s}, Break::identity_absent);
    check({0, 3, 5, TrendTimePoint{} + 3s}, Break::sequence_gap);
    check({0, 4, 6, TrendTimePoint{} + 30s}, Break::sparse_gap);
    check({1, 0, 1, TrendTimePoint{} + 31s}, Break::session_change);
    state.add_signals({{}, 0U, false, false}, {1, 1, 2, TrendTimePoint{} + 32s}, 0, totals(8));
    state.add_signals({0U, {}, false, false}, {0, 3, 3, TrendTimePoint{} + 33s}, 0, {});
    EXPECT_EQ(state.major_faults.finish().delta_count, 1U);
}

TEST(TrendSignalTest, KeepsLatestDeltaWhenCaptureSpacingChangesTheEstimate) {
    for (const auto elapsed : {4998ms, 5000ms, 5002ms}) {
        SCOPED_TRACE(elapsed.count());
        TrendSignalState state{};
        observe(state, 1, 0s, totals(0));
        observe(state, 2, 5s, totals(10));
        auto input = totals(11);
        input.psi_some_us = 4999010U;
        observe(state, 3, 5s + elapsed, input);
        const auto some = state.psi_some.finish_pressure();
        EXPECT_EQ(some.window.first_at, TrendTimePoint{} + 5s);
        EXPECT_EQ(some.window.last_at, TrendTimePoint{} + 5s + elapsed);
        EXPECT_EQ(some.window.break_reason, Break::none);
        EXPECT_EQ(some.delta_us, 4999000U);
        if (elapsed == 4998ms) {
            EXPECT_EQ(some.status, Status::invalid_interval);
            EXPECT_FALSE(some.stall_percent);
        } else {
            EXPECT_EQ(some.status, Status::available);
            ASSERT_TRUE(some.stall_percent);
            EXPECT_DOUBLE_EQ(*some.stall_percent, 499900.0 / static_cast<double>(elapsed.count()));
        }
        EXPECT_EQ(state.psi_full.finish_pressure().status, Status::available);
        EXPECT_EQ(state.refault_file.finish().delta_count, 1U);
    }
}

TEST(TrendSignalTest, RejectsExcessStallBeforeRoundingAndChecksDurationOverflow) {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    constexpr auto limit = maximum / 1000U;
    TrendSignalState state{};
    observe(state, 1, 0ms, totals(0));
    auto input = totals(maximum);
    input.psi_some_us = limit * 1000U;
    input.psi_full_us = limit * 1000U + 1U;
    observe(state, 2, std::chrono::milliseconds{limit}, input);
    EXPECT_EQ(state.psi_some.finish_pressure().stall_percent, 100.0);
    const auto excess = state.psi_full.finish_pressure();
    EXPECT_EQ(excess.status, Status::invalid_interval);
    EXPECT_EQ(excess.delta_us, limit * 1000U + 1U);
    EXPECT_FALSE(excess.stall_percent);
    EXPECT_EQ(state.major_faults.finish().delta_count, maximum);
    observe(state, 3, std::chrono::milliseconds{limit + 1U}, input);
    EXPECT_EQ(state.psi_full.finish_pressure().stall_percent, 0.0);
    observe(state, 4, std::chrono::milliseconds{2U * (limit + 1U)}, input);
    const auto overflow = state.psi_some.finish_pressure();
    EXPECT_EQ(overflow.status, Status::numeric_out_of_range);
    EXPECT_EQ(overflow.delta_us, 0U);
    EXPECT_FALSE(overflow.stall_percent);
    EXPECT_EQ(state.refault_file.finish().delta_count, 0U);
}

TEST(TrendSignalTest, DefensivelyRejectsNonPositiveCounterIntervals) {
    for (auto offset : {0ms, -1ms}) {
        TrendSignalState state{};
        observe(state, 1, 0ms, totals(0));
        observe(state, 2, offset, totals(1));
        expect_no_pressure(state.psi_full.finish_pressure(), Status::invalid_interval);
        EXPECT_EQ(state.refault_anon.finish().status, Status::invalid_interval);
        EXPECT_FALSE(state.refault_anon.finish().delta_count);
    }
}
} // namespace
} // namespace memoptima::trends

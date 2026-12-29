#include "trends/trend_signal_storage.hpp"

#include <limits>
#include <utility>

namespace memoptima::trends::detail {
namespace {
using Break = TrendSignalBreak;
using Status = TrendSignalStatus;

Break boundary(const TrendTransition &transition, const TrendSamplePosition &previous,
               const TrendSamplePosition &next) {
    if (transition.starts_epoch) {
        return Break::epoch_start;
    }
    if (previous.session_index != next.session_index) {
        return Break::session_change;
    }
    if (next.sample_ordinal <= previous.sample_ordinal ||
        next.sample_ordinal - previous.sample_ordinal != 1U) {
        return Break::identity_absent;
    }
    if (next.sample_sequence <= previous.sample_sequence ||
        next.sample_sequence - previous.sample_sequence != 1U) {
        return Break::sequence_gap;
    }
    return transition.sparse_gap ? Break::sparse_gap : Break::none;
}

Break missing_break(MissingSignal missing) {
    switch (missing) {
    case MissingSignal::absent_in_v1:
        return Break::absent_in_v1;
    case MissingSignal::not_exposed:
        return Break::not_exposed;
    case MissingSignal::unavailable:
        return Break::unavailable;
    }
    std::unreachable();
}

Status missing_status(Break reason) {
    if (reason == Break::absent_in_v1) {
        return Status::absent_in_v1;
    }
    return reason == Break::not_exposed ? Status::not_exposed : Status::unavailable;
}

std::uint64_t elapsed_ms(TrendTimePoint first, TrendTimePoint last) {
    // Unsigned subtraction covers ordered timestamps spanning more than INT64_MAX ms.
    return static_cast<std::uint64_t>(last.time_since_epoch().count()) -
           static_cast<std::uint64_t>(first.time_since_epoch().count());
}

void add(CounterState &state, const SignalReading &reading, Break reason, TrendTimePoint at) {
    if (const auto *missing = std::get_if<MissingSignal>(&reading)) {
        state = {};
        state.window.break_reason = missing_break(*missing);
        return;
    }
    auto &window = state.window;
    if (reason != Break::none || !window.last_at) {
        window = {1U, at, at, 0U, reason == Break::none ? window.break_reason : reason};
    } else {
        // Even a reset or invalid pair supplies the baseline for the next pair.
        const auto first = *window.last_at;
        window = {2U, first, at, at > first ? elapsed_ms(first, at) : 0U, Break::none};
        state.previous = state.latest;
    }
    state.latest = std::get<std::uint64_t>(reading);
}

void add(GaugeState &state, const SignalReading &reading, Break reason,
         const forecast::MemoryCurrentObservation &current) {
    auto &window = state.window;
    if (const auto *missing = std::get_if<MissingSignal>(&reading)) {
        state = {};
        window.break_reason = missing_break(*missing);
        return;
    }
    if (reason != Break::none) {
        state = {};
        window.break_reason = reason;
    }
    // A previous missing endpoint leaves its own reason on the empty window.
    if (!window.first_at) {
        window.first_at = current.captured_at;
    }
    ++window.observation_count;
    window.last_at = current.captured_at;
    window.elapsed_ms = elapsed_ms(*window.first_at, current.captured_at);
    state.signal.add({current.captured_at, std::get<std::uint64_t>(reading)});
    state.matched_current.add(current);
}

Status fit_status(forecast::MemoryCurrentForecastAvailability availability) {
    using Availability = forecast::MemoryCurrentForecastAvailability;
    switch (availability) {
    case Availability::available:
        return Status::available;
    case Availability::insufficient_observations:
        return Status::insufficient_observations;
    case Availability::insufficient_observation_window:
        return Status::insufficient_duration;
    case Availability::non_increasing_timestamps:
        return Status::invalid_interval;
    case Availability::numeric_result_unavailable:
        return Status::numeric_out_of_range;
    }
    std::unreachable();
}
} // namespace

void TrendSignalState::add_signals(const TrendTransition &transition,
                                   const TrendSamplePosition &position, std::uint64_t current_bytes,
                                   const TrendSignalInput &input) {
    if (!transition.receiving_slot) {
        return;
    }
    const auto reason = boundary(transition, endpoint, position);
    const forecast::MemoryCurrentObservation current{position.captured_at, current_bytes};
    add(anonymous, input.anonymous, reason, current);
    add(file_backed, input.file_backed, reason, current);
    add(shmem, input.shmem, reason, current);
    add(swap, input.swap, reason, current);
    add(psi_some, input.psi_some_us, reason, position.captured_at);
    add(psi_full, input.psi_full_us, reason, position.captured_at);
    add(refault_anon, input.refault_anon, reason, position.captured_at);
    add(refault_file, input.refault_file, reason, position.captured_at);
    add(major_faults, input.major_faults, reason, position.captured_at);
    endpoint = position;
}

TrendGaugeResult GaugeState::finish() const {
    if (window.observation_count == 0U) {
        const auto missing = missing_status(window.break_reason);
        return {window, missing, std::nullopt, missing, std::nullopt};
    }
    const auto gauge = signal.finish();
    const auto current = matched_current.finish();
    return {window, fit_status(gauge.availability()), gauge.growth_bytes_per_second(),
            fit_status(current.availability()), current.growth_bytes_per_second()};
}

TrendCounterResult CounterState::finish() const {
    if (window.observation_count == 0U) {
        return {window, missing_status(window.break_reason), std::nullopt};
    }
    if (window.observation_count == 1U) {
        return {window, Status::insufficient_observations, std::nullopt};
    }
    if (latest < previous) {
        return {window, Status::counter_reset, std::nullopt};
    }
    if (window.elapsed_ms == 0U) {
        return {window, Status::invalid_interval, std::nullopt};
    }
    return {window, Status::available, latest - previous};
}

TrendPressureResult CounterState::finish_pressure() const {
    const auto counter = finish();
    if (!counter.delta_count) {
        return {window, counter.status, std::nullopt, std::nullopt};
    }
    // A valid counter difference survives failure of the capture-based estimate.
    const auto delta = *counter.delta_count;
    constexpr std::uint64_t kMicrosecondsPerMillisecond = 1000U;
    if (window.elapsed_ms >
        std::numeric_limits<std::uint64_t>::max() / kMicrosecondsPerMillisecond) {
        return {window, Status::numeric_out_of_range, delta, std::nullopt};
    }
    const auto elapsed_us = window.elapsed_ms * kMicrosecondsPerMillisecond;
    // Compare exact integers before conversion. A one-microsecond excess can round away.
    if (delta > elapsed_us) {
        return {window, Status::invalid_interval, delta, std::nullopt};
    }
    const auto percent =
        100.0L * static_cast<long double>(delta) / static_cast<long double>(elapsed_us);
    return {window, Status::available, delta, static_cast<double>(percent)};
}
} // namespace memoptima::trends::detail

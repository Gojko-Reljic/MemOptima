#include "trends/trend_signal_storage.hpp"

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
    // The analyzer splits epochs before non-increasing captures. Unsigned subtraction
    // also covers ordered timestamps spanning more than INT64_MAX milliseconds.
    window.elapsed_ms = static_cast<std::uint64_t>(current.captured_at.time_since_epoch().count()) -
                        static_cast<std::uint64_t>(window.first_at->time_since_epoch().count());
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

void TrendSignalState::add_gauges(const TrendTransition &transition,
                                  const TrendSamplePosition &position, std::uint64_t current_bytes,
                                  const TrendSignalInput &input) {
    if (!transition.receiving_slot) {
        return;
    }
    const auto reason = boundary(transition, endpoint, position);
    const forecast::MemoryCurrentObservation current{position.captured_at, current_bytes};
    add(anonymous, input.anonymous, reason, current);
    add(file_backed, input.file_backed, reason, current);
    add(swap, input.swap, reason, current);
    endpoint = position;
}

TrendGaugeResult GaugeState::finish() const {
    if (window.observation_count == 0U) {
        Status missing = Status::unavailable;
        if (window.break_reason == Break::absent_in_v1) {
            missing = Status::absent_in_v1;
        } else if (window.break_reason == Break::not_exposed) {
            missing = Status::not_exposed;
        }
        return {window, missing, std::nullopt, missing, std::nullopt};
    }
    const auto gauge = signal.finish();
    const auto current = matched_current.finish();
    return {window, fit_status(gauge.availability()), gauge.growth_bytes_per_second(),
            fit_status(current.availability()), current.growth_bytes_per_second()};
}
} // namespace memoptima::trends::detail

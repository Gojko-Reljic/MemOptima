#include <memoptima/trends/trend_analyzer.hpp>

#include <memoptima/sampling/output_contract.hpp>

#include "trends/trend_transition.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace memoptima::trends {
namespace {

constexpr std::size_t kMaximumActiveEpochs = 4096U;
std::optional<TrendContinuityBreakReason> continuity_break(const TrendEpochResult &result,
                                                           const TrendObservation &observation,
                                                           TrendTimePoint captured_at) {
    if (!observation.current_memory_bytes) {
        return TrendContinuityBreakReason::current_memory_unavailable;
    }
    if (captured_at <= result.last_observed_at) {
        return TrendContinuityBreakReason::non_increasing_timestamp;
    }
    if (observation.maximum_memory.kind != result.maximum_memory.kind ||
        observation.maximum_memory.bytes != result.maximum_memory.bytes) {
        return TrendContinuityBreakReason::memory_maximum_changed;
    }
    return std::nullopt;
}

std::uint64_t elapsed_ms(TrendTimePoint first, TrendTimePoint last) {
    // Unsigned subtraction represents the full span between ordered signed timestamps.
    return static_cast<std::uint64_t>(last.time_since_epoch().count()) -
           static_cast<std::uint64_t>(first.time_since_epoch().count());
}

TrendTimeToLimitResult
evaluate_time_to_limit(const TrendEpochResult &epoch,
                       const forecast::MemoryCurrentForecast *const current_memory_forecast) {
    using Status = TrendTimeToLimitStatus;
    const auto [maximum_kind, maximum_bytes] = epoch.maximum_memory;
    const auto latest_bytes = epoch.current_memory.last_bytes;
    if (maximum_kind == TrendMemoryMaximumKind::finite && latest_bytes >= maximum_bytes) {
        return {Status::already_at_or_above_maximum, std::nullopt};
    }
    if (maximum_kind == TrendMemoryMaximumKind::unlimited) {
        return {Status::unlimited_maximum, std::nullopt};
    }
    if (maximum_kind == TrendMemoryMaximumKind::unavailable) {
        return {Status::unavailable_maximum, std::nullopt};
    }
    if (epoch.quality == TrendEvidenceQuality::sparse) {
        return {Status::sparse_evidence, std::nullopt};
    }
    const auto growth = epoch.current_memory.growth_bytes_per_second;
    if (!growth) {
        return {Status::rate_unavailable, std::nullopt};
    }
    if (*growth <= 0.0) {
        return {Status::non_positive_growth, std::nullopt};
    }

    if (current_memory_forecast == nullptr) {
        return {Status::rate_unavailable, std::nullopt};
    }
    const auto duration =
        current_memory_forecast->estimate_duration_to(latest_bytes, maximum_bytes);
    switch (duration.availability) {
    case forecast::MemoryCurrentDurationAvailability::available:
        return {Status::available, duration.duration_ms};
    case forecast::MemoryCurrentDurationAvailability::forecast_unavailable:
        return {Status::rate_unavailable, std::nullopt};
    case forecast::MemoryCurrentDurationAvailability::non_positive_growth:
        return {Status::non_positive_growth, std::nullopt};
    case forecast::MemoryCurrentDurationAvailability::target_not_above_current:
        return {Status::already_at_or_above_maximum, std::nullopt};
    case forecast::MemoryCurrentDurationAvailability::duration_out_of_range:
        return {Status::duration_out_of_range, std::nullopt};
    }
    return {Status::duration_out_of_range, std::nullopt};
}

} // namespace

std::expected<void, TrendAnalyzerError>
TrendAnalyzer::begin_session(const TrendSessionStart &start) {
    if (state_ != State::between_sessions) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_event_sequence,
                                                  "A session can begin only between sessions."});
    }

    session_interval_ms_ = start.requested_interval_ms;
    state_ = State::in_session;
    return {};
}

std::expected<void, TrendAnalyzerError>
TrendAnalyzer::begin_sample(const TrendSampleStart &sample) {
    if (state_ != State::in_session) {
        return std::unexpected(
            TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_event_sequence,
                               "A sample can begin only in an open session with no open sample."});
    }

    sample_time_ = sample.captured_at;
    state_ = State::in_sample;
    return {};
}

std::expected<void, TrendAnalyzerError>
TrendAnalyzer::observe(const TrendObservation &observation) {
    return observe_with_transition(observation, nullptr);
}

std::expected<void, TrendAnalyzerError>
TrendAnalyzer::observe_with_transition(const TrendObservation &observation,
                                       detail::TrendTransition *transition) {
    if (state_ != State::in_sample) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_event_sequence,
                                                  "An observation requires an open sample."});
    }

    const auto [kind, bytes] = observation.maximum_memory;
    const bool canonical_maximum = kind == TrendMemoryMaximumKind::finite ||
                                   (bytes == 0 && (kind == TrendMemoryMaximumKind::unlimited ||
                                                   kind == TrendMemoryMaximumKind::unavailable));
    if (!canonical_maximum) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_observation,
                                                  "The maximum memory value is not canonical."});
    }

    if (sample_identities_.contains(observation.identity)) {
        return std::unexpected(TrendAnalyzerError{
            TrendAnalyzerErrorCode::duplicate_observation,
            "The container identity already has an observation in this sample."});
    }
    if (sample_identities_.size() >= sampling::kSamplingMaximumContainersPerSample) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::resource_limit_exceeded,
                                                  "The sample identity limit was reached."});
    }

    const auto epoch_count = epochs_.size();
    const auto latest = latest_epoch_by_identity_.find(observation.identity);
    const auto previous_index =
        latest == latest_epoch_by_identity_.end() ? epoch_count : latest->second;
    const bool has_previous = previous_index != epoch_count;
    const bool has_active = has_previous && !epochs_[previous_index].result.termination_reason;
    const auto reason =
        has_active ? continuity_break(epochs_[previous_index].result, observation, sample_time_)
                   : std::nullopt;
    const bool starts_epoch = observation.current_memory_bytes && (!has_active || reason);

    if (starts_epoch && !has_active && active_epoch_count_ >= kMaximumActiveEpochs) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::resource_limit_exceeded,
                                                  "The active epoch limit was reached."});
    }
    if (starts_epoch && epoch_count >= detail::kMaximumEpochResults) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::resource_limit_exceeded,
                                                  "The total epoch result limit was reached."});
    }

    const auto sample_entry = sample_identities_.insert(observation.identity).first;
    if (starts_epoch) {
        const auto index = has_previous ? epochs_[previous_index].result.epoch_index + 1U : 1U;
        try {
            start_epoch(observation.identity, *observation.current_memory_bytes,
                        observation.maximum_memory, index);
        } catch (...) {
            sample_identities_.erase(sample_entry);
            throw;
        }
        ++active_epoch_count_;
    }

    bool sparse_gap = false;
    if (reason) {
        epochs_[previous_index].result.termination_reason = reason;
        --active_epoch_count_;
    } else if (has_active && observation.current_memory_bytes) {
        sparse_gap = append_observation(epochs_[previous_index], *observation.current_memory_bytes);
    }

    if (transition != nullptr) {
        if (reason) {
            transition->closed_slot = previous_index;
        }
        if (observation.current_memory_bytes) {
            transition->receiving_slot = starts_epoch ? epoch_count : previous_index;
        }
        transition->starts_epoch = starts_epoch;
        transition->sparse_gap = sparse_gap;
    }

    return {};
}

void TrendAnalyzer::start_epoch(const TrendContainerIdentity &identity,
                                const std::uint64_t current_memory_bytes,
                                const TrendMemoryMaximum &maximum_memory,
                                const std::uint32_t epoch_index) {
    const auto slot = epochs_.size();
    epochs_.push_back({
        .result = {.identity = identity,
                   .epoch_index = epoch_index,
                   .first_observed_at = sample_time_,
                   .last_observed_at = sample_time_,
                   .observation_count = 1,
                   .observation_window_ms = 0,
                   .largest_gap_ms = 0,
                   .quality = TrendEvidenceQuality::continuous,
                   .contains_incomplete_session = false,
                   .termination_reason = std::nullopt,
                   .current_memory = {.first_bytes = current_memory_bytes,
                                      .last_bytes = current_memory_bytes,
                                      .rate_status = TrendRateStatus::insufficient_observations,
                                      .growth_bytes_per_second = std::nullopt},
                   .maximum_memory = maximum_memory,
                   .time_to_limit = {.status = TrendTimeToLimitStatus::rate_unavailable,
                                     .estimated_duration_ms = std::nullopt}},
        .last_interval_ms = session_interval_ms_,
        .observed_in_session = true,
        .current_memory_accumulator = {},
        .forecast = std::nullopt,
    });
    try {
        latest_epoch_by_identity_.insert_or_assign(identity, slot);
    } catch (...) {
        epochs_.pop_back();
        throw;
    }
    epochs_.back().current_memory_accumulator.add(
        {.captured_at = sample_time_, .current_memory_bytes = current_memory_bytes});
}

bool TrendAnalyzer::append_observation(Epoch &epoch, std::uint64_t current_bytes) {
    auto &result = epoch.result;
    const auto gap = elapsed_ms(result.last_observed_at, sample_time_);
    const auto interval = std::max(epoch.last_interval_ms, session_interval_ms_);
    // Compare against twice the interval without overflowing for a large declared interval.
    const bool sparse_gap = gap > interval && gap - interval > interval;
    if (sparse_gap) {
        result.quality = TrendEvidenceQuality::sparse;
    }
    result.largest_gap_ms = std::max(result.largest_gap_ms, gap);
    result.last_observed_at = sample_time_;
    result.observation_window_ms = elapsed_ms(result.first_observed_at, sample_time_);
    result.current_memory.last_bytes = current_bytes;
    ++result.observation_count;
    epoch.current_memory_accumulator.add(
        {.captured_at = sample_time_, .current_memory_bytes = current_bytes});
    epoch.last_interval_ms = session_interval_ms_;
    epoch.observed_in_session = true;
    return sparse_gap;
}

void TrendAnalyzer::finalize_rate(Epoch &epoch) {
    auto &result = epoch.result;
    const auto forecast = epoch.current_memory_accumulator.finish();
    switch (forecast.availability()) {
    case forecast::MemoryCurrentForecastAvailability::available:
        result.current_memory.growth_bytes_per_second = forecast.growth_bytes_per_second();
        result.current_memory.rate_status = TrendRateStatus::available;
        epoch.forecast = forecast;
        return;
    case forecast::MemoryCurrentForecastAvailability::insufficient_observations:
        return;
    case forecast::MemoryCurrentForecastAvailability::insufficient_observation_window:
        result.current_memory.rate_status = TrendRateStatus::insufficient_duration;
        return;
    case forecast::MemoryCurrentForecastAvailability::non_increasing_timestamps:
    case forecast::MemoryCurrentForecastAvailability::numeric_result_unavailable:
        throw std::overflow_error(
            "The calculated current-memory rate is outside the supported range.");
    }
}

std::expected<void, TrendAnalyzerError> TrendAnalyzer::end_sample() {
    if (state_ != State::in_sample) {
        return std::unexpected(TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_event_sequence,
                                                  "Ending a sample requires an open sample."});
    }

    // An absent identity keeps its last observation so its next one measures the full gap.
    sample_identities_.clear();
    state_ = State::in_session;
    return {};
}

std::expected<void, TrendAnalyzerError> TrendAnalyzer::end_session(const TrendSessionEnd &end) {
    if (state_ != State::in_session) {
        return std::unexpected(
            TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_event_sequence,
                               "Ending a session requires an open session with no open sample."});
    }

    for (auto &epoch : epochs_) {
        if (end.incomplete && epoch.observed_in_session) {
            epoch.result.contains_incomplete_session = true;
        }
        epoch.observed_in_session = false;
    }
    state_ = State::between_sessions;
    return {};
}

std::expected<TrendAnalysisSummary, TrendAnalyzerError> TrendAnalyzer::finalize_epochs() {
    if (state_ != State::between_sessions) {
        return std::unexpected(TrendAnalyzerError{
            TrendAnalyzerErrorCode::invalid_event_sequence,
            "Finishing analysis requires closed sessions and an unfinished analyzer."});
    }

    TrendAnalysisSummary summary{};
    // Validate each rate before moving any results out of the analyzer.
    for (auto &epoch : epochs_) {
        finalize_rate(epoch);
        epoch.result.time_to_limit =
            evaluate_time_to_limit(epoch.result, epoch.forecast ? &*epoch.forecast : nullptr);
    }
    for (auto &epoch : epochs_) {
        if (epoch.result.quality == TrendEvidenceQuality::sparse) {
            ++summary.sparse_epoch_count;
        }
        if (epoch.result.contains_incomplete_session) {
            ++summary.incomplete_epoch_count;
        }
        if (epoch.result.current_memory.rate_status == TrendRateStatus::available) {
            ++summary.rate_available_epoch_count;
        }
        if (epoch.result.time_to_limit.status == TrendTimeToLimitStatus::available) {
            ++summary.time_to_limit_available_epoch_count;
        }
    }
    summary.epoch_count = epochs_.size();
    summary.continuous_epoch_count = summary.epoch_count - summary.sparse_epoch_count;
    latest_epoch_by_identity_.clear();
    state_ = State::finished;
    return summary;
}

std::expected<TrendAnalysis, TrendAnalyzerError> TrendAnalyzer::finish() {
    TrendAnalysis analysis{};
    analysis.epochs.reserve(epochs_.size());
    const auto summary = detail::TrendReplayAccess::finish_in_order(
        *this, [&](TrendEpochResult &&epoch) { analysis.epochs.push_back(std::move(epoch)); });
    if (!summary) {
        return std::unexpected(summary.error());
    }
    analysis.summary = *summary;
    std::ranges::sort(analysis.epochs, {}, [](const TrendEpochResult &epoch) {
        return std::tie(epoch.identity, epoch.epoch_index);
    });

    return analysis;
}

} // namespace memoptima::trends

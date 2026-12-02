#include <memoptima/forecast/memory_current_forecast.hpp>

#include <cassert>
#include <cmath>
#include <limits>

namespace memoptima::forecast {
namespace {

constexpr std::size_t kMinimumObservationCount = 3U;
constexpr auto kMinimumObservationWindow = std::chrono::seconds{10};

} // namespace

MemoryCurrentForecast::MemoryCurrentForecast(FittedModel model) : model_(model) {}

MemoryCurrentForecast::MemoryCurrentForecast(
    const MemoryCurrentForecastAvailability unavailable_reason)
    : model_(std::unexpected{unavailable_reason}) {
    assert(unavailable_reason != MemoryCurrentForecastAvailability::available);
}

MemoryCurrentForecastAvailability MemoryCurrentForecast::availability() const {
    return model_ ? MemoryCurrentForecastAvailability::available : model_.error();
}

std::optional<double> MemoryCurrentForecast::growth_bytes_per_second() const {
    if (!model_) {
        return std::nullopt;
    }
    return model_->growth_bytes_per_second;
}

MemoryCurrentProjection
MemoryCurrentForecast::project_after(const std::chrono::milliseconds elapsed) const {
    if (!model_) {
        return {MemoryCurrentProjectionAvailability::forecast_unavailable, std::nullopt};
    }
    if (elapsed < std::chrono::milliseconds::zero()) {
        return {MemoryCurrentProjectionAvailability::numeric_result_unavailable, std::nullopt};
    }

    const long double elapsed_seconds =
        static_cast<long double>(elapsed.count()) / static_cast<long double>(1000U);
    const long double projected =
        std::fma(static_cast<long double>(model_->growth_bytes_per_second),
                 model_->latest_offset_seconds + elapsed_seconds, model_->intercept_offset_bytes) +
        model_->memory_baseline_bytes;
    const long double clamped = std::max(projected, 0.0L);
    const long double rounded = std::round(clamped);
    const long double upper_bound = std::ldexp(1.0L, std::numeric_limits<std::uint64_t>::digits);
    if (!std::isfinite(projected) || !std::isfinite(clamped) || !std::isfinite(rounded) ||
        rounded >= upper_bound) {
        return {MemoryCurrentProjectionAvailability::numeric_result_unavailable, std::nullopt};
    }

    return {MemoryCurrentProjectionAvailability::available, static_cast<std::uint64_t>(rounded)};
}

MemoryCurrentDurationEstimate
MemoryCurrentForecast::estimate_duration_to(const std::uint64_t current_memory_bytes,
                                            const std::uint64_t target_memory_bytes) const {
    if (!model_) {
        return {MemoryCurrentDurationAvailability::forecast_unavailable, std::nullopt};
    }
    if (target_memory_bytes <= current_memory_bytes) {
        return {MemoryCurrentDurationAvailability::target_not_above_current, std::nullopt};
    }
    if (model_->growth_bytes_per_second <= 0.0) {
        return {MemoryCurrentDurationAvailability::non_positive_growth, std::nullopt};
    }

    const long double scaled_variance = 1000.0L * model_->time_variance_sum;
    const long double milliseconds_per_byte = scaled_variance / model_->time_memory_covariance_sum;
    const long double remainder =
        std::fma(-milliseconds_per_byte, model_->time_memory_covariance_sum, scaled_variance) +
        std::fma(1000.0L, model_->time_variance_sum, -scaled_variance);
    const auto bytes_remaining = target_memory_bytes - current_memory_bytes;
    const long double correction =
        static_cast<long double>(bytes_remaining) * remainder / model_->time_memory_covariance_sum;
    const long double duration_ms = std::floor(
        std::fma(static_cast<long double>(bytes_remaining), milliseconds_per_byte, correction));
    const long double upper_bound = std::ldexp(1.0L, std::numeric_limits<std::uint64_t>::digits);
    if (!std::isfinite(duration_ms) || duration_ms < 0.0L || duration_ms >= upper_bound) {
        return {MemoryCurrentDurationAvailability::duration_out_of_range, std::nullopt};
    }

    return {MemoryCurrentDurationAvailability::available, static_cast<std::uint64_t>(duration_ms)};
}

void MemoryCurrentForecastAccumulator::add(const MemoryCurrentObservation &observation) {
    if (!series_) {
        series_ = SeriesState{
            .first_captured_at = observation.captured_at,
            .first_current_memory_bytes = observation.current_memory_bytes,
            .last_captured_at = observation.captured_at,
            .observation_count = 0U,
            .invalid_series_reason = std::nullopt,
            .mean_time_seconds = 0.0L,
            .mean_memory_bytes = 0.0L,
            .time_variance_sum = 0.0L,
            .time_memory_covariance_sum = 0.0L,
        };
    }
    SeriesState &series = *series_;
    if (series.observation_count != 0U && observation.captured_at <= series.last_captured_at) {
        series.invalid_series_reason = MemoryCurrentForecastAvailability::non_increasing_timestamps;
    }

    const long double time_seconds =
        (static_cast<long double>(observation.captured_at.time_since_epoch().count()) -
         static_cast<long double>(series.first_captured_at.time_since_epoch().count())) /
        static_cast<long double>(1000U);
    const long double memory_bytes =
        observation.current_memory_bytes >= series.first_current_memory_bytes
            ? static_cast<long double>(observation.current_memory_bytes -
                                       series.first_current_memory_bytes)
            : -static_cast<long double>(series.first_current_memory_bytes -
                                        observation.current_memory_bytes);
    ++series.observation_count;
    const long double count = static_cast<long double>(series.observation_count);
    const long double time_delta = time_seconds - series.mean_time_seconds;
    const long double memory_delta = memory_bytes - series.mean_memory_bytes;
    series.mean_time_seconds += time_delta / count;
    series.mean_memory_bytes += memory_delta / count;
    const long double weight = static_cast<long double>(series.observation_count - 1U) / count;
    series.time_variance_sum += weight * time_delta * time_delta;
    series.time_memory_covariance_sum += weight * time_delta * memory_delta;
    series.last_captured_at = observation.captured_at;
}

MemoryCurrentForecast MemoryCurrentForecastAccumulator::finish() const {
    const auto unavailable = [](const MemoryCurrentForecastAvailability availability) {
        return MemoryCurrentForecast{availability};
    };

    if (!series_ || series_->observation_count < kMinimumObservationCount) {
        return unavailable(MemoryCurrentForecastAvailability::insufficient_observations);
    }
    const SeriesState &series = *series_;
    if (series.invalid_series_reason.has_value()) {
        return unavailable(*series.invalid_series_reason);
    }

    const long double observation_window_ms =
        static_cast<long double>(series.last_captured_at.time_since_epoch().count()) -
        static_cast<long double>(series.first_captured_at.time_since_epoch().count());
    if (observation_window_ms <
        static_cast<long double>(
            std::chrono::duration_cast<std::chrono::milliseconds>(kMinimumObservationWindow)
                .count())) {
        return unavailable(MemoryCurrentForecastAvailability::insufficient_observation_window);
    }

    const long double slope = series.time_memory_covariance_sum / series.time_variance_sum;
    const long double intercept_offset =
        series.mean_memory_bytes - slope * series.mean_time_seconds;
    const double growth = static_cast<double>(slope);
    const long double latest_offset_seconds =
        (static_cast<long double>(series.last_captured_at.time_since_epoch().count()) -
         static_cast<long double>(series.first_captured_at.time_since_epoch().count())) /
        static_cast<long double>(1000U);
    if (!std::isfinite(slope) || !std::isfinite(intercept_offset) || !std::isfinite(growth) ||
        !std::isfinite(latest_offset_seconds)) {
        return unavailable(MemoryCurrentForecastAvailability::numeric_result_unavailable);
    }

    return MemoryCurrentForecast{MemoryCurrentForecast::FittedModel{
        .growth_bytes_per_second = growth,
        .memory_baseline_bytes = static_cast<long double>(series.first_current_memory_bytes),
        .intercept_offset_bytes = intercept_offset,
        .latest_offset_seconds = latest_offset_seconds,
        .time_variance_sum = series.time_variance_sum,
        .time_memory_covariance_sum = series.time_memory_covariance_sum,
    }};
}

MemoryCurrentForecast
fit_memory_current_forecast(const std::span<const MemoryCurrentObservation> observations) {
    MemoryCurrentForecastAccumulator accumulator;
    for (const MemoryCurrentObservation &observation : observations) {
        accumulator.add(observation);
    }
    return accumulator.finish();
}

} // namespace memoptima::forecast

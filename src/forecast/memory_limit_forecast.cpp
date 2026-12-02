#include <memoptima/forecast/memory_limit_forecast.hpp>

#include <limits>

namespace memoptima::forecast {
namespace {

[[nodiscard]] MemoryLimitForecast unavailable(MemoryLimitForecastAvailability availability,
                                              std::optional<double> growth = std::nullopt) {
    return {
        .availability = availability,
        .growth_bytes_per_second = growth,
        .estimated_time_to_memory_max = std::nullopt,
    };
}

[[nodiscard]] MemoryLimitForecastAvailability
map_current_memory_availability(const MemoryCurrentForecastAvailability availability) {
    switch (availability) {
    case MemoryCurrentForecastAvailability::available:
        return MemoryLimitForecastAvailability::available;
    case MemoryCurrentForecastAvailability::insufficient_observations:
        return MemoryLimitForecastAvailability::insufficient_observations;
    case MemoryCurrentForecastAvailability::insufficient_observation_window:
        return MemoryLimitForecastAvailability::insufficient_observation_window;
    case MemoryCurrentForecastAvailability::non_increasing_timestamps:
        return MemoryLimitForecastAvailability::non_increasing_timestamps;
    case MemoryCurrentForecastAvailability::numeric_result_unavailable:
        return MemoryLimitForecastAvailability::numeric_result_unavailable;
    }
    return MemoryLimitForecastAvailability::numeric_result_unavailable;
}

} // namespace

void MemoryLimitForecastAccumulator::add(const MemoryLimitObservation &observation) {
    if (!series_) {
        series_ = LimitSeriesState{
            .memory_max_bytes = observation.memory_max_bytes,
            .latest_current_memory_bytes = observation.current_memory_bytes,
        };
    } else {
        if (observation.memory_max_bytes != series_->memory_max_bytes) {
            series_->memory_max_changed = true;
        }
        series_->latest_current_memory_bytes = observation.current_memory_bytes;
    }

    current_memory_accumulator_.add({.captured_at = observation.captured_at,
                                     .current_memory_bytes = observation.current_memory_bytes});
}

MemoryLimitForecast MemoryLimitForecastAccumulator::finish() const {
    const MemoryCurrentForecast current_memory_forecast = current_memory_accumulator_.finish();
    const std::optional<double> growth = current_memory_forecast.growth_bytes_per_second();
    if (!growth) {
        return unavailable(map_current_memory_availability(current_memory_forecast.availability()));
    }
    const double growth_bytes_per_second = *growth;

    // A fitted current-memory forecast requires observations, which initialize series_ in add().
    if (!series_) {
        return unavailable(MemoryLimitForecastAvailability::numeric_result_unavailable);
    }
    const LimitSeriesState &series = *series_;

    if (series.memory_max_changed) {
        return unavailable(MemoryLimitForecastAvailability::unstable_memory_max);
    }
    if (series.latest_current_memory_bytes >= series.memory_max_bytes) {
        return unavailable(MemoryLimitForecastAvailability::already_at_or_above_memory_max);
    }

    if (growth_bytes_per_second <= 0.0) {
        return unavailable(MemoryLimitForecastAvailability::non_positive_growth,
                           growth_bytes_per_second);
    }

    const auto duration = current_memory_forecast.estimate_duration_to(
        series.latest_current_memory_bytes, series.memory_max_bytes);
    if (duration.availability == MemoryCurrentDurationAvailability::duration_out_of_range) {
        return unavailable(MemoryLimitForecastAvailability::time_to_limit_out_of_range,
                           growth_bytes_per_second);
    }
    if (duration.availability != MemoryCurrentDurationAvailability::available ||
        !duration.duration_ms) {
        return unavailable(MemoryLimitForecastAvailability::numeric_result_unavailable,
                           growth_bytes_per_second);
    }
    constexpr auto kMaximumOperationalDurationMilliseconds =
        static_cast<std::uint64_t>(std::numeric_limits<std::chrono::milliseconds::rep>::max());
    if (*duration.duration_ms > kMaximumOperationalDurationMilliseconds) {
        return unavailable(MemoryLimitForecastAvailability::time_to_limit_out_of_range,
                           growth_bytes_per_second);
    }

    return {
        .availability = MemoryLimitForecastAvailability::available,
        .growth_bytes_per_second = growth_bytes_per_second,
        .estimated_time_to_memory_max =
            std::chrono::milliseconds{
                static_cast<std::chrono::milliseconds::rep>(*duration.duration_ms)},
    };
}

MemoryLimitForecast forecast_memory_limit(std::span<const MemoryLimitObservation> observations) {
    MemoryLimitForecastAccumulator accumulator;
    for (const MemoryLimitObservation &observation : observations) {
        accumulator.add(observation);
    }
    return accumulator.finish();
}

} // namespace memoptima::forecast

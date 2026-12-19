#include <memoptima/forecast/evidence_forecast.hpp>

#include <memoptima/evidence/evidence_artifact_stream.hpp>

#include <map>

namespace memoptima::forecast {
namespace {

#if defined(INCLUDE_NLOHMANN_JSON_HPP_) || defined(INCLUDE_NLOHMANN_JSON_FWD_HPP_) ||              \
    defined(MEMOPTIMA_PRIVATE_EVIDENCE_ARTIFACT_READER)
#error "Evidence consumers must use the typed ArtifactSink stream, not JSON or the private reader."
#endif

struct State {
    MemoryLimitForecastAccumulator accumulator;
    std::uint32_t observed{};
    EvidenceForecastStatus status{EvidenceForecastStatus::available};
};

struct ForecastObservation {
    std::optional<std::uint64_t> current_memory_bytes;
    evidence::ArtifactMemoryLimit maximum_memory;
};

[[nodiscard]] bool equivalent(const ForecastObservation &left, const ForecastObservation &right) {
    return left.current_memory_bytes == right.current_memory_bytes &&
           left.maximum_memory.kind == right.maximum_memory.kind &&
           left.maximum_memory.bytes == right.maximum_memory.bytes;
}

EvidenceForecastStatus map_status(MemoryLimitForecastAvailability value) {
    switch (value) {
    case MemoryLimitForecastAvailability::available:
        return EvidenceForecastStatus::available;
    case MemoryLimitForecastAvailability::insufficient_observations:
        return EvidenceForecastStatus::unavailable_insufficient_observations;
    case MemoryLimitForecastAvailability::insufficient_observation_window:
        return EvidenceForecastStatus::unavailable_insufficient_observation_window;
    case MemoryLimitForecastAvailability::non_increasing_timestamps:
        return EvidenceForecastStatus::unavailable_non_increasing_timestamps;
    case MemoryLimitForecastAvailability::unstable_memory_max:
        return EvidenceForecastStatus::unavailable_unstable_memory_max;
    case MemoryLimitForecastAvailability::already_at_or_above_memory_max:
        return EvidenceForecastStatus::unavailable_already_at_or_above_memory_max;
    case MemoryLimitForecastAvailability::non_positive_growth:
        return EvidenceForecastStatus::unavailable_non_positive_growth;
    case MemoryLimitForecastAvailability::time_to_limit_out_of_range:
        return EvidenceForecastStatus::unavailable_time_to_limit_out_of_range;
    case MemoryLimitForecastAvailability::numeric_result_unavailable:
        return EvidenceForecastStatus::unavailable_numeric_result;
    }
    return EvidenceForecastStatus::unavailable_numeric_result;
}

class Sink final : public evidence::ArtifactSink {
  public:
    bool accepts_schema_v2() const noexcept override { return true; }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &) override {
        return {};
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSample &sample) override {
        ++samples_;
        std::map<std::string, ForecastObservation> sample_observations;
        for (const auto &container : sample.containers) {
            const ForecastObservation observation{.current_memory_bytes =
                                                      container.current_memory_bytes,
                                                  .maximum_memory = container.maximum_memory};
            const auto [position, inserted] =
                sample_observations.emplace(container.identity.container_id, observation);
            if (!inserted) {
                if (!equivalent(position->second, observation)) {
                    return failure(sample.line_number,
                                   "a canonical container ID has conflicting memory observations "
                                   "in one sample.");
                }
                continue;
            }

            auto &state = states_[container.identity.container_id];
            ++state.observed;
            if (state.status != EvidenceForecastStatus::available) {
                continue;
            }
            if (!container.current_memory_bytes.has_value()) {
                state.status = EvidenceForecastStatus::unavailable_current_memory;
                continue;
            }
            if (container.maximum_memory.kind == evidence::ArtifactMemoryLimitKind::unavailable) {
                state.status = EvidenceForecastStatus::unavailable_memory_max;
                continue;
            }
            if (container.maximum_memory.kind == evidence::ArtifactMemoryLimitKind::unlimited) {
                state.status = EvidenceForecastStatus::not_applicable_unlimited_memory_max;
                continue;
            }
            state.accumulator.add({sample.captured_at, *container.current_memory_bytes,
                                   container.maximum_memory.bytes});
        }
        return {};
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionEnd &) override {
        return {};
    }

    std::uint32_t samples() const { return samples_; }
    std::map<std::string, State> &states() { return states_; }

  private:
    [[nodiscard]] static std::unexpected<evidence::ArtifactTraversalError>
    failure(const std::uint64_t line_number, std::string detail) {
        return std::unexpected(evidence::ArtifactTraversalError{
            .detail = "Line " + std::to_string(line_number) + ": " + std::move(detail),
        });
    }

    std::uint32_t samples_{};
    std::map<std::string, State> states_;
};
} // namespace
std::expected<EvidenceForecastSummary, EvidenceForecastError>
forecast_evidence_artifact(const std::filesystem::path &path) {
    Sink sink;
    const auto traversal = evidence::traverse_artifact(path, sink);
    if (!traversal)
        return std::unexpected(EvidenceForecastError{traversal.error().detail});
    EvidenceForecastSummary result{path, traversal->incomplete, sink.samples(), {}};
    for (auto &[id, state] : sink.states()) {
        if (state.observed != sink.samples())
            state.status = EvidenceForecastStatus::unavailable_container_not_observed_continuously;
        const auto forecast = state.accumulator.finish();
        if (state.status == EvidenceForecastStatus::available)
            state.status = map_status(forecast.availability);
        const bool is_available = state.status == EvidenceForecastStatus::available;
        result.containers.push_back(
            {id, state.observed, state.status,
             is_available ? forecast.growth_bytes_per_second : std::nullopt,
             is_available ? forecast.estimated_time_to_memory_max : std::nullopt});
    }
    return result;
}
} // namespace memoptima::forecast

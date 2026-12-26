#pragma once

#include <memoptima/evidence/container_identity.hpp>
#include <memoptima/forecast/memory_current_forecast.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#define MEMOPTIMA_TRENDS_PUBLIC_API 1

namespace memoptima::trends {

using TrendTimePoint = std::chrono::sys_time<std::chrono::milliseconds>;
using TrendContainerIdentity = evidence::ContainerIdentity;

enum class TrendMemoryMaximumKind {
    finite,
    unlimited,
    unavailable,
};

struct TrendMemoryMaximum {
    TrendMemoryMaximumKind kind;
    std::uint64_t bytes{};
};

struct TrendSessionStart {
    TrendTimePoint started_at;
    std::uint64_t requested_interval_ms;
};

struct TrendSampleStart {
    TrendTimePoint captured_at;
};

struct TrendObservation {
    TrendContainerIdentity identity;
    std::optional<std::uint64_t> current_memory_bytes;
    TrendMemoryMaximum maximum_memory;
};

struct TrendSessionEnd {
    bool incomplete;
};

enum class TrendAnalyzerErrorCode {
    invalid_event_sequence,
    duplicate_observation,
    invalid_observation,
    resource_limit_exceeded,
};

struct TrendAnalyzerError {
    TrendAnalyzerErrorCode code;
    std::string detail;
};

enum class TrendRateStatus {
    available,
    insufficient_observations,
    insufficient_duration,
};

enum class TrendTimeToLimitStatus {
    available,
    rate_unavailable,
    non_positive_growth,
    sparse_evidence,
    unlimited_maximum,
    unavailable_maximum,
    already_at_or_above_maximum,
    duration_out_of_range,
};

enum class TrendEvidenceQuality {
    continuous,
    sparse,
};

enum class TrendContinuityBreakReason {
    current_memory_unavailable,
    memory_maximum_changed,
    non_increasing_timestamp,
};

struct TrendCurrentMemoryResult {
    std::uint64_t first_bytes;
    std::uint64_t last_bytes;
    TrendRateStatus rate_status;
    std::optional<double> growth_bytes_per_second;
};

struct TrendTimeToLimitResult {
    TrendTimeToLimitStatus status;
    std::optional<std::uint64_t> estimated_duration_ms;
};

struct TrendEpochResult {
    TrendContainerIdentity identity;
    std::uint32_t epoch_index;
    TrendTimePoint first_observed_at;
    TrendTimePoint last_observed_at;
    std::uint64_t observation_count;
    std::uint64_t observation_window_ms;
    std::uint64_t largest_gap_ms;
    TrendEvidenceQuality quality;
    bool contains_incomplete_session;
    std::optional<TrendContinuityBreakReason> termination_reason;
    TrendCurrentMemoryResult current_memory;
    TrendMemoryMaximum maximum_memory;
    TrendTimeToLimitResult time_to_limit;
};

struct TrendAnalysisSummary {
    std::uint64_t epoch_count;
    std::uint64_t continuous_epoch_count;
    std::uint64_t sparse_epoch_count;
    std::uint64_t incomplete_epoch_count;
    std::uint64_t rate_available_epoch_count;
    std::uint64_t time_to_limit_available_epoch_count;
};

struct TrendAnalysis {
    TrendAnalysisSummary summary;
    std::vector<TrendEpochResult> epochs;
};

namespace detail {
struct TrendTransition;
struct TrendReplayAccess;
} // namespace detail

class TrendAnalyzer {
  public:
    [[nodiscard]] std::expected<void, TrendAnalyzerError>
    begin_session(const TrendSessionStart &start);

    [[nodiscard]] std::expected<void, TrendAnalyzerError>
    begin_sample(const TrendSampleStart &sample);

    [[nodiscard]] std::expected<void, TrendAnalyzerError>
    observe(const TrendObservation &observation);

    [[nodiscard]] std::expected<void, TrendAnalyzerError> end_sample();

    [[nodiscard]] std::expected<void, TrendAnalyzerError> end_session(const TrendSessionEnd &end);

    // Returns epoch metadata, current-memory rates, and time-to-limit results.
    [[nodiscard]] std::expected<TrendAnalysis, TrendAnalyzerError> finish();

  private:
    enum class State {
        between_sessions,
        in_session,
        in_sample,
        finished,
    };

    struct Epoch {
        TrendEpochResult result;
        std::uint64_t last_interval_ms;
        bool observed_in_session;
        forecast::MemoryCurrentForecastAccumulator current_memory_accumulator;
        std::optional<forecast::MemoryCurrentForecast> forecast;
    };

    friend struct detail::TrendReplayAccess;
    [[nodiscard]] std::expected<void, TrendAnalyzerError>
    observe_with_transition(const TrendObservation &observation,
                            detail::TrendTransition *transition);

    void start_epoch(const TrendContainerIdentity &identity, std::uint64_t current_memory_bytes,
                     const TrendMemoryMaximum &maximum_memory, std::uint32_t epoch_index);
    bool append_observation(Epoch &epoch, std::uint64_t current_bytes);
    [[nodiscard]] std::expected<TrendAnalysisSummary, TrendAnalyzerError> finalize_epochs();
    static void finalize_rate(Epoch &epoch);

    State state_{State::between_sessions};
    std::uint64_t session_interval_ms_{};
    TrendTimePoint sample_time_{};
    std::set<TrendContainerIdentity> sample_identities_;
    std::map<TrendContainerIdentity, std::size_t> latest_epoch_by_identity_;
    std::vector<Epoch> epochs_;
    std::size_t active_epoch_count_{};
};

} // namespace memoptima::trends

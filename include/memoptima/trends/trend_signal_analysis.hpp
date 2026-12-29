#pragma once

#include <memoptima/trends/trend_analysis_service.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

namespace memoptima::trends {

enum class TrendSignalStatus : std::uint8_t {
    absent_in_v1,
    not_exposed,
    unavailable,
    insufficient_observations,
    insufficient_duration,
    counter_reset,
    invalid_interval,
    numeric_out_of_range,
    available,
};

enum class TrendSignalBreak : std::uint8_t {
    none,
    epoch_start,
    session_change,
    identity_absent,
    sequence_gap,
    sparse_gap,
    absent_in_v1,
    not_exposed,
    unavailable,
};

// Zero-based position in the original manifest, independent of replay order.
struct TrendSignalSession {
    std::size_t manifest_index;
    std::uint32_t schema_version;
    TrendTimePoint started_at;
    std::uint64_t requested_interval_ms;
    bool incomplete;
};

// Empty windows omit both timestamps. Invalid pairs retain both attempted endpoints.
struct TrendSignalWindow {
    std::uint64_t observation_count;
    std::optional<TrendTimePoint> first_at;
    std::optional<TrendTimePoint> last_at;
    std::uint64_t elapsed_ms;
    TrendSignalBreak break_reason;
};

// Each numeric value is present exactly when its corresponding status is available.
// Both slopes use this gauge's window, which may be shorter than the legacy epoch.
struct TrendGaugeResult {
    TrendSignalWindow window;
    TrendSignalStatus status;
    std::optional<double> bytes_per_second;
    TrendSignalStatus current_status;
    std::optional<double> current_bytes_per_second;
};

// status describes the stall estimate over the adjacent UTC sample captures.
// stall_percent is present exactly for available. Check delta_us independently:
// an eligible counter difference survives an invalid or overflowing denominator.
struct TrendPressureResult {
    TrendSignalWindow window;
    TrendSignalStatus status;
    std::optional<std::uint64_t> delta_us;
    std::optional<double> stall_percent;
};

struct TrendCounterResult {
    TrendSignalWindow window;
    TrendSignalStatus status;
    std::optional<std::uint64_t> delta_count;
};

// The zero-based replay session and one-based sample identify the last eligible current.
struct TrendSignalEpoch {
    TrendEpochResult epoch;
    std::size_t session_index;
    std::uint32_t sample_sequence;
    TrendGaugeResult anonymous;
    TrendGaugeResult file_backed;
    TrendGaugeResult shmem;
    TrendGaugeResult swap;
    TrendPressureResult psi_some;
    TrendPressureResult psi_full;
    TrendCounterResult refault_anon;
    TrendCounterResult refault_file;
    TrendCounterResult major_faults;
};

struct TrendSignalAnalysis {
    TrendAnalysisSummary summary;
    std::vector<TrendSignalSession> sessions;
    std::vector<TrendSignalEpoch> epochs;
};

// Replays the manifest once after catalog validation. Returns no partial rows on failure.
[[nodiscard]] std::expected<TrendSignalAnalysis, TrendAnalysisError>
analyze_trend_signal_manifest(const evidence::ArtifactManifest &manifest);

} // namespace memoptima::trends

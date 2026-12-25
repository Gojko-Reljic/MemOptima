#pragma once

#include <memoptima/evidence/evidence_artifact_stream.hpp>
#include <memoptima/trends/trend_signal_analysis.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <variant>

namespace memoptima::trends::detail {

struct TrendSamplePosition {
    std::size_t session_index;
    std::uint64_t sample_ordinal;
    std::uint32_t sample_sequence;
    TrendTimePoint captured_at;
};

// Missing reasons are distinct from an observed zero, including for cumulative counters.
enum class MissingSignal : std::uint8_t { absent_in_v1, not_exposed, unavailable };
using SignalReading = std::variant<MissingSignal, std::uint64_t>;

struct TrendSignalInput {
    SignalReading anonymous;
    SignalReading file_backed;
    SignalReading shmem;
    SignalReading swap;
    SignalReading psi_some_us;
    SignalReading psi_full_us;
    SignalReading refault_anon;
    SignalReading refault_file;
    SignalReading major_faults;
};

// Copy only the nine scalar readings. No references survive the replay callback.
[[nodiscard]] std::expected<TrendSignalInput, evidence::ArtifactTraversalError>
project_trend_signals(std::uint32_t schema_version,
                      const evidence::ArtifactContainerObservation &container);

} // namespace memoptima::trends::detail

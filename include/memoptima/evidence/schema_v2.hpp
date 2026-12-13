#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace memoptima::evidence {

// Names one cgroup file whose successful read, absence, or diagnostic explains schema-v2 signals.
enum class ArtifactMemorySource : std::uint8_t {
    memory_current,
    memory_min,
    memory_low,
    memory_high,
    memory_max,
    memory_peak,
    memory_events,
    memory_events_local,
    memory_stat,
    memory_swap_current,
    memory_swap_high,
    memory_swap_max,
    memory_swap_peak,
    memory_swap_events,
    memory_pressure,
};

// Names one nullable schema-v2 signal in the depth-first order required for not_exposed_metrics.
enum class ArtifactMemoryMetric : std::uint8_t {
    current_bytes,
    min_bytes,
    low_bytes,
    high_bytes,
    max_bytes,
    peak_bytes,
    events_low,
    events_high,
    events_max,
    events_oom,
    events_oom_kill,
    events_oom_group_kill,
    events_local_low,
    events_local_high,
    events_local_max,
    events_local_oom,
    events_local_oom_kill,
    events_local_oom_group_kill,
    stat_anonymous_bytes,
    stat_file_backed_bytes,
    stat_inactive_file_bytes,
    stat_active_file_bytes,
    stat_shmem_bytes,
    stat_file_dirty_bytes,
    stat_file_writeback_bytes,
    stat_workingset_refault_anon,
    stat_workingset_refault_file,
    stat_pgmajfault,
    swap_current_bytes,
    swap_high_bytes,
    swap_max_bytes,
    swap_peak_bytes,
    swap_events_high,
    swap_events_max,
    swap_events_fail,
    psi_some,
    psi_full,
};

enum class ArtifactUnavailableSourceCode : std::uint8_t {
    not_found,
    permission_denied,
    read_failed,
    size_limit_exceeded,
    invalid_syntax,
    duplicate_key,
    numeric_overflow,
};

struct ArtifactUnavailableSourceDiagnostic {
    ArtifactMemorySource source;
    ArtifactUnavailableSourceCode code;
    std::string detail;
};

struct ArtifactMemoryMetricNotExposed {
    ArtifactMemoryMetric metric;
};

struct ArtifactMemoryMetricUnavailable {
    ArtifactMemorySource source;
};

// A schema-v2 signal is either observed, known not to be exposed, or unavailable from one source.
template <typename Value>
using ArtifactMemorySignal =
    std::variant<Value, ArtifactMemoryMetricNotExposed, ArtifactMemoryMetricUnavailable>;

enum class ArtifactFiniteOrUnlimitedMemoryLimitKind : std::uint8_t {
    finite,
    unlimited,
};

struct ArtifactFiniteOrUnlimitedMemoryLimit {
    ArtifactFiniteOrUnlimitedMemoryLimitKind kind;
    std::uint64_t bytes{};
};

struct ArtifactPsiMeasurement {
    std::uint16_t average_10_centipercent;
    std::uint16_t average_60_centipercent;
    std::uint16_t average_300_centipercent;
    std::uint64_t total_microseconds;
};

[[nodiscard]] std::string_view artifact_memory_source_name(ArtifactMemorySource source);
[[nodiscard]] std::optional<ArtifactMemorySource>
artifact_memory_source_from_name(std::string_view name);

[[nodiscard]] std::string_view artifact_memory_metric_name(ArtifactMemoryMetric metric);
[[nodiscard]] std::optional<ArtifactMemoryMetric>
artifact_memory_metric_from_name(std::string_view name);
[[nodiscard]] std::optional<ArtifactMemorySource>
artifact_memory_metric_source(ArtifactMemoryMetric metric);
[[nodiscard]] bool artifact_memory_metric_accepts_unlimited(ArtifactMemoryMetric metric);

[[nodiscard]] std::string_view
artifact_unavailable_source_code_name(ArtifactUnavailableSourceCode code);
[[nodiscard]] std::optional<ArtifactUnavailableSourceCode>
artifact_unavailable_source_code_from_name(std::string_view name);
[[nodiscard]] std::string_view
artifact_unavailable_source_canonical_detail(ArtifactUnavailableSourceCode code);
[[nodiscard]] bool artifact_unavailable_source_has_canonical_detail(
    const ArtifactUnavailableSourceDiagnostic &diagnostic);

} // namespace memoptima::evidence

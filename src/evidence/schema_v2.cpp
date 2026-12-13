#include <memoptima/evidence/schema_v2.hpp>

#include <array>
#include <utility>

namespace memoptima::evidence {
namespace {

template <typename Enum> struct NamedValue {
    Enum value;
    std::string_view name;
};

constexpr std::array kSources{
    NamedValue{ArtifactMemorySource::memory_current, "memory.current"},
    NamedValue{ArtifactMemorySource::memory_min, "memory.min"},
    NamedValue{ArtifactMemorySource::memory_low, "memory.low"},
    NamedValue{ArtifactMemorySource::memory_high, "memory.high"},
    NamedValue{ArtifactMemorySource::memory_max, "memory.max"},
    NamedValue{ArtifactMemorySource::memory_peak, "memory.peak"},
    NamedValue{ArtifactMemorySource::memory_events, "memory.events"},
    NamedValue{ArtifactMemorySource::memory_events_local, "memory.events.local"},
    NamedValue{ArtifactMemorySource::memory_stat, "memory.stat"},
    NamedValue{ArtifactMemorySource::memory_swap_current, "memory.swap.current"},
    NamedValue{ArtifactMemorySource::memory_swap_high, "memory.swap.high"},
    NamedValue{ArtifactMemorySource::memory_swap_max, "memory.swap.max"},
    NamedValue{ArtifactMemorySource::memory_swap_peak, "memory.swap.peak"},
    NamedValue{ArtifactMemorySource::memory_swap_events, "memory.swap.events"},
    NamedValue{ArtifactMemorySource::memory_pressure, "memory.pressure"},
};

struct MetricDefinition {
    ArtifactMemoryMetric metric;
    std::string_view name;
    ArtifactMemorySource source;
    bool accepts_unlimited;
};

constexpr std::array kMetrics{
    MetricDefinition{ArtifactMemoryMetric::current_bytes, "memory.current_bytes",
                     ArtifactMemorySource::memory_current, false},
    MetricDefinition{ArtifactMemoryMetric::min_bytes, "memory.min_bytes",
                     ArtifactMemorySource::memory_min, true},
    MetricDefinition{ArtifactMemoryMetric::low_bytes, "memory.low_bytes",
                     ArtifactMemorySource::memory_low, true},
    MetricDefinition{ArtifactMemoryMetric::high_bytes, "memory.high_bytes",
                     ArtifactMemorySource::memory_high, true},
    MetricDefinition{ArtifactMemoryMetric::max_bytes, "memory.max_bytes",
                     ArtifactMemorySource::memory_max, true},
    MetricDefinition{ArtifactMemoryMetric::peak_bytes, "memory.peak_bytes",
                     ArtifactMemorySource::memory_peak, false},
    MetricDefinition{ArtifactMemoryMetric::events_low, "memory.events.low",
                     ArtifactMemorySource::memory_events, false},
    MetricDefinition{ArtifactMemoryMetric::events_high, "memory.events.high",
                     ArtifactMemorySource::memory_events, false},
    MetricDefinition{ArtifactMemoryMetric::events_max, "memory.events.max",
                     ArtifactMemorySource::memory_events, false},
    MetricDefinition{ArtifactMemoryMetric::events_oom, "memory.events.oom",
                     ArtifactMemorySource::memory_events, false},
    MetricDefinition{ArtifactMemoryMetric::events_oom_kill, "memory.events.oom_kill",
                     ArtifactMemorySource::memory_events, false},
    MetricDefinition{ArtifactMemoryMetric::events_oom_group_kill, "memory.events.oom_group_kill",
                     ArtifactMemorySource::memory_events, false},
    MetricDefinition{ArtifactMemoryMetric::events_local_low, "memory.events_local.low",
                     ArtifactMemorySource::memory_events_local, false},
    MetricDefinition{ArtifactMemoryMetric::events_local_high, "memory.events_local.high",
                     ArtifactMemorySource::memory_events_local, false},
    MetricDefinition{ArtifactMemoryMetric::events_local_max, "memory.events_local.max",
                     ArtifactMemorySource::memory_events_local, false},
    MetricDefinition{ArtifactMemoryMetric::events_local_oom, "memory.events_local.oom",
                     ArtifactMemorySource::memory_events_local, false},
    MetricDefinition{ArtifactMemoryMetric::events_local_oom_kill, "memory.events_local.oom_kill",
                     ArtifactMemorySource::memory_events_local, false},
    MetricDefinition{ArtifactMemoryMetric::events_local_oom_group_kill,
                     "memory.events_local.oom_group_kill",
                     ArtifactMemorySource::memory_events_local, false},
    MetricDefinition{ArtifactMemoryMetric::stat_anonymous_bytes, "memory.stat.anonymous_bytes",
                     ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_file_backed_bytes, "memory.stat.file_backed_bytes",
                     ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_inactive_file_bytes,
                     "memory.stat.inactive_file_bytes", ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_active_file_bytes, "memory.stat.active_file_bytes",
                     ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_shmem_bytes, "memory.stat.shmem_bytes",
                     ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_file_dirty_bytes, "memory.stat.file_dirty_bytes",
                     ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_file_writeback_bytes,
                     "memory.stat.file_writeback_bytes", ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::stat_workingset_refault_anon,
                     "memory.stat.workingset_refault_anon", ArtifactMemorySource::memory_stat,
                     false},
    MetricDefinition{ArtifactMemoryMetric::stat_workingset_refault_file,
                     "memory.stat.workingset_refault_file", ArtifactMemorySource::memory_stat,
                     false},
    MetricDefinition{ArtifactMemoryMetric::stat_pgmajfault, "memory.stat.pgmajfault",
                     ArtifactMemorySource::memory_stat, false},
    MetricDefinition{ArtifactMemoryMetric::swap_current_bytes, "memory.swap.current_bytes",
                     ArtifactMemorySource::memory_swap_current, false},
    MetricDefinition{ArtifactMemoryMetric::swap_high_bytes, "memory.swap.high_bytes",
                     ArtifactMemorySource::memory_swap_high, true},
    MetricDefinition{ArtifactMemoryMetric::swap_max_bytes, "memory.swap.max_bytes",
                     ArtifactMemorySource::memory_swap_max, true},
    MetricDefinition{ArtifactMemoryMetric::swap_peak_bytes, "memory.swap.peak_bytes",
                     ArtifactMemorySource::memory_swap_peak, false},
    MetricDefinition{ArtifactMemoryMetric::swap_events_high, "memory.swap.events.high",
                     ArtifactMemorySource::memory_swap_events, false},
    MetricDefinition{ArtifactMemoryMetric::swap_events_max, "memory.swap.events.max",
                     ArtifactMemorySource::memory_swap_events, false},
    MetricDefinition{ArtifactMemoryMetric::swap_events_fail, "memory.swap.events.fail",
                     ArtifactMemorySource::memory_swap_events, false},
    MetricDefinition{ArtifactMemoryMetric::psi_some, "memory.psi.some",
                     ArtifactMemorySource::memory_pressure, false},
    MetricDefinition{ArtifactMemoryMetric::psi_full, "memory.psi.full",
                     ArtifactMemorySource::memory_pressure, false},
};

struct DiagnosticDefinition {
    ArtifactUnavailableSourceCode code;
    std::string_view name;
    std::string_view detail;
};

constexpr std::array kDiagnosticCodes{
    DiagnosticDefinition{ArtifactUnavailableSourceCode::not_found, "not_found",
                         "The source file was not found."},
    DiagnosticDefinition{ArtifactUnavailableSourceCode::permission_denied, "permission_denied",
                         "Permission was denied while reading the source file."},
    DiagnosticDefinition{ArtifactUnavailableSourceCode::read_failed, "read_failed",
                         "The source file could not be read."},
    DiagnosticDefinition{ArtifactUnavailableSourceCode::size_limit_exceeded, "size_limit_exceeded",
                         "The source file exceeds the configured size limit."},
    DiagnosticDefinition{ArtifactUnavailableSourceCode::invalid_syntax, "invalid_syntax",
                         "The source file has invalid syntax."},
    DiagnosticDefinition{ArtifactUnavailableSourceCode::duplicate_key, "duplicate_key",
                         "The source file contains a duplicate key."},
    DiagnosticDefinition{ArtifactUnavailableSourceCode::numeric_overflow, "numeric_overflow",
                         "A numeric value in the source file exceeds the supported range."},
};

template <typename Enum, std::size_t Size>
[[nodiscard]] constexpr std::string_view
name_for(const std::array<NamedValue<Enum>, Size> &definitions, Enum value) {
    for (const auto &definition : definitions)
        if (definition.value == value)
            return definition.name;
    return {};
}

template <typename Enum, std::size_t Size>
[[nodiscard]] constexpr std::optional<Enum>
value_for(const std::array<NamedValue<Enum>, Size> &definitions, std::string_view name) {
    for (const auto &definition : definitions)
        if (definition.name == name)
            return definition.value;
    return std::nullopt;
}

[[nodiscard]] constexpr const MetricDefinition *metric_definition(ArtifactMemoryMetric metric) {
    for (const auto &definition : kMetrics)
        if (definition.metric == metric)
            return &definition;
    return nullptr;
}

[[nodiscard]] constexpr const DiagnosticDefinition *
diagnostic_definition(ArtifactUnavailableSourceCode code) {
    for (const auto &definition : kDiagnosticCodes)
        if (definition.code == code)
            return &definition;
    return nullptr;
}

} // namespace

std::string_view artifact_memory_source_name(ArtifactMemorySource source) {
    return name_for(kSources, source);
}

std::optional<ArtifactMemorySource> artifact_memory_source_from_name(std::string_view name) {
    return value_for(kSources, name);
}

std::string_view artifact_memory_metric_name(ArtifactMemoryMetric metric) {
    const auto *definition = metric_definition(metric);
    return definition == nullptr ? std::string_view{} : definition->name;
}

std::optional<ArtifactMemoryMetric> artifact_memory_metric_from_name(std::string_view name) {
    for (const auto &definition : kMetrics)
        if (definition.name == name)
            return definition.metric;
    return std::nullopt;
}

std::optional<ArtifactMemorySource> artifact_memory_metric_source(ArtifactMemoryMetric metric) {
    const auto *definition = metric_definition(metric);
    if (definition == nullptr)
        return std::nullopt;
    return definition->source;
}

bool artifact_memory_metric_accepts_unlimited(ArtifactMemoryMetric metric) {
    const auto *definition = metric_definition(metric);
    return definition != nullptr && definition->accepts_unlimited;
}

std::string_view artifact_unavailable_source_code_name(ArtifactUnavailableSourceCode code) {
    const auto *definition = diagnostic_definition(code);
    return definition == nullptr ? std::string_view{} : definition->name;
}

std::optional<ArtifactUnavailableSourceCode>
artifact_unavailable_source_code_from_name(std::string_view name) {
    for (const auto &definition : kDiagnosticCodes)
        if (definition.name == name)
            return definition.code;
    return std::nullopt;
}

std::string_view artifact_unavailable_source_canonical_detail(ArtifactUnavailableSourceCode code) {
    const auto *definition = diagnostic_definition(code);
    return definition == nullptr ? std::string_view{} : definition->detail;
}

bool artifact_unavailable_source_has_canonical_detail(
    const ArtifactUnavailableSourceDiagnostic &diagnostic) {
    const auto *definition = diagnostic_definition(diagnostic.code);
    return definition != nullptr && diagnostic.detail == definition->detail;
}

} // namespace memoptima::evidence

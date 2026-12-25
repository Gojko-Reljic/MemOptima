#include "trends/trend_signal_input.hpp"
#include "trends/trend_signal_storage.hpp"

#include <memoptima/artifact/schema_v2_vocabulary.hpp>
#include <memoptima/evidence/schema_v2.hpp>

#include <array>
#include <optional>

namespace memoptima::trends::detail {
namespace {
using Metric = artifact::ArtifactMemoryMetric;

struct Binding {
    Metric metric;
    SignalReading TrendSignalInput::*field;
};

constexpr std::array bindings{
    Binding{Metric::stat_anonymous_bytes, &TrendSignalInput::anonymous},
    Binding{Metric::stat_file_backed_bytes, &TrendSignalInput::file_backed},
    Binding{Metric::stat_shmem_bytes, &TrendSignalInput::shmem},
    Binding{Metric::swap_current_bytes, &TrendSignalInput::swap},
    Binding{Metric::psi_some, &TrendSignalInput::psi_some_us},
    Binding{Metric::psi_full, &TrendSignalInput::psi_full_us},
    Binding{Metric::stat_workingset_refault_anon, &TrendSignalInput::refault_anon},
    Binding{Metric::stat_workingset_refault_file, &TrendSignalInput::refault_file},
    Binding{Metric::stat_pgmajfault, &TrendSignalInput::major_faults},
};

std::optional<SignalReading> read_signal(const evidence::ArtifactSchemaV2Memory &memory,
                                         Metric metric) {
    const auto &signal = memory.signals.at(static_cast<std::size_t>(metric));
    if (const auto *missing = std::get_if<evidence::ArtifactMemoryMetricNotExposed>(&signal)) {
        if (missing->metric == metric) {
            return MissingSignal::not_exposed;
        }
    } else if (const auto *failure =
                   std::get_if<evidence::ArtifactMemoryMetricUnavailable>(&signal)) {
        if (artifact::artifact_memory_metric_source(metric) == failure->source) {
            return MissingSignal::unavailable;
        }
    } else if (const auto *value = std::get_if<evidence::ArtifactSchemaV2MemoryValue>(&signal)) {
        if (metric == Metric::psi_some || metric == Metric::psi_full) {
            if (const auto *psi = std::get_if<evidence::ArtifactPsiMeasurement>(value)) {
                return psi->total_microseconds;
            }
        } else if (const auto *number = std::get_if<std::uint64_t>(value)) {
            return *number;
        }
    }
    return std::nullopt;
}
} // namespace

std::expected<TrendSignalInput, evidence::ArtifactTraversalError>
project_trend_signals(std::uint32_t schema_version,
                      const evidence::ArtifactContainerObservation &container) {
    if (schema_version == 1 && !container.schema_v2_memory) {
        return TrendSignalInput{};
    }
    if (schema_version != 2 || !container.schema_v2_memory) {
        return std::unexpected(evidence::ArtifactTraversalError{
            .detail = "Trend signal payload does not match the session schema."});
    }
    TrendSignalInput input{};
    for (const auto &binding : bindings) {
        const auto reading = read_signal(*container.schema_v2_memory, binding.metric);
        if (!reading) {
            return std::unexpected(evidence::ArtifactTraversalError{
                .detail = "Invalid typed memory signal during trend replay."});
        }
        input.*binding.field = *reading;
    }
    return input;
}
} // namespace memoptima::trends::detail

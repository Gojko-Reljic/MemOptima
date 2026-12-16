#include "sampling/schema_v2_model.hpp"

#include <utility>

namespace memoptima::sampling::detail {
namespace {

template <typename Enum> [[nodiscard]] constexpr std::size_t index(const Enum value) {
    return static_cast<std::size_t>(value);
}

[[nodiscard]] std::optional<SchemaV2MemoryValue>
map_metric_value(const linux::CgroupMemoryV2Metric metric,
                 const linux::CgroupMemoryV2MetricValue &value) {
    const bool accepts_unlimited = linux::cgroup_memory_v2_metric_accepts_unlimited(metric);
    if (const auto *bytes = std::get_if<std::uint64_t>(&value)) {
        if (accepts_unlimited || metric == linux::CgroupMemoryV2Metric::psi_some ||
            metric == linux::CgroupMemoryV2Metric::psi_full)
            return std::nullopt;
        return SchemaV2MemoryValue{*bytes};
    }
    if (const auto *limit = std::get_if<linux::CgroupMemoryV2MemoryLimit>(&value)) {
        if (!accepts_unlimited || (limit->kind != linux::CgroupMemoryV2MemoryLimitKind::finite &&
                                   limit->kind != linux::CgroupMemoryV2MemoryLimitKind::unlimited))
            return std::nullopt;
        return SchemaV2MemoryValue{artifact::ArtifactFiniteOrUnlimitedMemoryLimit{
            .kind = limit->kind == linux::CgroupMemoryV2MemoryLimitKind::finite
                        ? artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::finite
                        : artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::unlimited,
            .bytes = limit->bytes}};
    }
    const auto *psi = std::get_if<linux::CgroupMemoryV2PsiMeasurement>(&value);
    if (psi == nullptr ||
        (metric != linux::CgroupMemoryV2Metric::psi_some &&
         metric != linux::CgroupMemoryV2Metric::psi_full) ||
        psi->average_10_centipercent > 10'000U || psi->average_60_centipercent > 10'000U ||
        psi->average_300_centipercent > 10'000U)
        return std::nullopt;
    return SchemaV2MemoryValue{
        evidence::ArtifactPsiMeasurement{.average_10_centipercent = psi->average_10_centipercent,
                                         .average_60_centipercent = psi->average_60_centipercent,
                                         .average_300_centipercent = psi->average_300_centipercent,
                                         .total_microseconds = psi->total_microseconds}};
}

} // namespace

std::optional<artifact::ArtifactMemorySource>
map_cgroup_memory_v2_source(const linux::CgroupMemoryV2Source source) {
    switch (source) {
    case linux::CgroupMemoryV2Source::memory_current:
        return artifact::ArtifactMemorySource::memory_current;
    case linux::CgroupMemoryV2Source::memory_min:
        return artifact::ArtifactMemorySource::memory_min;
    case linux::CgroupMemoryV2Source::memory_low:
        return artifact::ArtifactMemorySource::memory_low;
    case linux::CgroupMemoryV2Source::memory_high:
        return artifact::ArtifactMemorySource::memory_high;
    case linux::CgroupMemoryV2Source::memory_max:
        return artifact::ArtifactMemorySource::memory_max;
    case linux::CgroupMemoryV2Source::memory_peak:
        return artifact::ArtifactMemorySource::memory_peak;
    case linux::CgroupMemoryV2Source::memory_events:
        return artifact::ArtifactMemorySource::memory_events;
    case linux::CgroupMemoryV2Source::memory_events_local:
        return artifact::ArtifactMemorySource::memory_events_local;
    case linux::CgroupMemoryV2Source::memory_stat:
        return artifact::ArtifactMemorySource::memory_stat;
    case linux::CgroupMemoryV2Source::memory_swap_current:
        return artifact::ArtifactMemorySource::memory_swap_current;
    case linux::CgroupMemoryV2Source::memory_swap_high:
        return artifact::ArtifactMemorySource::memory_swap_high;
    case linux::CgroupMemoryV2Source::memory_swap_max:
        return artifact::ArtifactMemorySource::memory_swap_max;
    case linux::CgroupMemoryV2Source::memory_swap_peak:
        return artifact::ArtifactMemorySource::memory_swap_peak;
    case linux::CgroupMemoryV2Source::memory_swap_events:
        return artifact::ArtifactMemorySource::memory_swap_events;
    case linux::CgroupMemoryV2Source::memory_pressure:
        return artifact::ArtifactMemorySource::memory_pressure;
    }
    return std::nullopt;
}

std::optional<linux::CgroupMemoryV2Source>
map_artifact_memory_source(const artifact::ArtifactMemorySource source) {
    switch (source) {
    case artifact::ArtifactMemorySource::memory_current:
        return linux::CgroupMemoryV2Source::memory_current;
    case artifact::ArtifactMemorySource::memory_min:
        return linux::CgroupMemoryV2Source::memory_min;
    case artifact::ArtifactMemorySource::memory_low:
        return linux::CgroupMemoryV2Source::memory_low;
    case artifact::ArtifactMemorySource::memory_high:
        return linux::CgroupMemoryV2Source::memory_high;
    case artifact::ArtifactMemorySource::memory_max:
        return linux::CgroupMemoryV2Source::memory_max;
    case artifact::ArtifactMemorySource::memory_peak:
        return linux::CgroupMemoryV2Source::memory_peak;
    case artifact::ArtifactMemorySource::memory_events:
        return linux::CgroupMemoryV2Source::memory_events;
    case artifact::ArtifactMemorySource::memory_events_local:
        return linux::CgroupMemoryV2Source::memory_events_local;
    case artifact::ArtifactMemorySource::memory_stat:
        return linux::CgroupMemoryV2Source::memory_stat;
    case artifact::ArtifactMemorySource::memory_swap_current:
        return linux::CgroupMemoryV2Source::memory_swap_current;
    case artifact::ArtifactMemorySource::memory_swap_high:
        return linux::CgroupMemoryV2Source::memory_swap_high;
    case artifact::ArtifactMemorySource::memory_swap_max:
        return linux::CgroupMemoryV2Source::memory_swap_max;
    case artifact::ArtifactMemorySource::memory_swap_peak:
        return linux::CgroupMemoryV2Source::memory_swap_peak;
    case artifact::ArtifactMemorySource::memory_swap_events:
        return linux::CgroupMemoryV2Source::memory_swap_events;
    case artifact::ArtifactMemorySource::memory_pressure:
        return linux::CgroupMemoryV2Source::memory_pressure;
    }
    return std::nullopt;
}

std::optional<artifact::ArtifactUnavailableSourceCode> map_cgroup_memory_v2_unavailable_source_code(
    const linux::CgroupMemoryV2UnavailableSourceCode code) {
    switch (code) {
    case linux::CgroupMemoryV2UnavailableSourceCode::not_found:
        return artifact::ArtifactUnavailableSourceCode::not_found;
    case linux::CgroupMemoryV2UnavailableSourceCode::permission_denied:
        return artifact::ArtifactUnavailableSourceCode::permission_denied;
    case linux::CgroupMemoryV2UnavailableSourceCode::read_failed:
        return artifact::ArtifactUnavailableSourceCode::read_failed;
    case linux::CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded:
        return artifact::ArtifactUnavailableSourceCode::size_limit_exceeded;
    case linux::CgroupMemoryV2UnavailableSourceCode::invalid_syntax:
        return artifact::ArtifactUnavailableSourceCode::invalid_syntax;
    case linux::CgroupMemoryV2UnavailableSourceCode::duplicate_key:
        return artifact::ArtifactUnavailableSourceCode::duplicate_key;
    case linux::CgroupMemoryV2UnavailableSourceCode::numeric_overflow:
        return artifact::ArtifactUnavailableSourceCode::numeric_overflow;
    }
    return std::nullopt;
}

std::optional<linux::CgroupMemoryV2UnavailableSourceCode>
map_artifact_unavailable_source_code(const artifact::ArtifactUnavailableSourceCode code) {
    switch (code) {
    case artifact::ArtifactUnavailableSourceCode::not_found:
        return linux::CgroupMemoryV2UnavailableSourceCode::not_found;
    case artifact::ArtifactUnavailableSourceCode::permission_denied:
        return linux::CgroupMemoryV2UnavailableSourceCode::permission_denied;
    case artifact::ArtifactUnavailableSourceCode::read_failed:
        return linux::CgroupMemoryV2UnavailableSourceCode::read_failed;
    case artifact::ArtifactUnavailableSourceCode::size_limit_exceeded:
        return linux::CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded;
    case artifact::ArtifactUnavailableSourceCode::invalid_syntax:
        return linux::CgroupMemoryV2UnavailableSourceCode::invalid_syntax;
    case artifact::ArtifactUnavailableSourceCode::duplicate_key:
        return linux::CgroupMemoryV2UnavailableSourceCode::duplicate_key;
    case artifact::ArtifactUnavailableSourceCode::numeric_overflow:
        return linux::CgroupMemoryV2UnavailableSourceCode::numeric_overflow;
    }
    return std::nullopt;
}

std::optional<artifact::ArtifactMemoryMetric>
map_cgroup_memory_v2_metric(const linux::CgroupMemoryV2Metric metric) {
    switch (metric) {
    case linux::CgroupMemoryV2Metric::current_bytes:
        return artifact::ArtifactMemoryMetric::current_bytes;
    case linux::CgroupMemoryV2Metric::min_bytes:
        return artifact::ArtifactMemoryMetric::min_bytes;
    case linux::CgroupMemoryV2Metric::low_bytes:
        return artifact::ArtifactMemoryMetric::low_bytes;
    case linux::CgroupMemoryV2Metric::high_bytes:
        return artifact::ArtifactMemoryMetric::high_bytes;
    case linux::CgroupMemoryV2Metric::max_bytes:
        return artifact::ArtifactMemoryMetric::max_bytes;
    case linux::CgroupMemoryV2Metric::peak_bytes:
        return artifact::ArtifactMemoryMetric::peak_bytes;
    case linux::CgroupMemoryV2Metric::events_low:
        return artifact::ArtifactMemoryMetric::events_low;
    case linux::CgroupMemoryV2Metric::events_high:
        return artifact::ArtifactMemoryMetric::events_high;
    case linux::CgroupMemoryV2Metric::events_max:
        return artifact::ArtifactMemoryMetric::events_max;
    case linux::CgroupMemoryV2Metric::events_oom:
        return artifact::ArtifactMemoryMetric::events_oom;
    case linux::CgroupMemoryV2Metric::events_oom_kill:
        return artifact::ArtifactMemoryMetric::events_oom_kill;
    case linux::CgroupMemoryV2Metric::events_oom_group_kill:
        return artifact::ArtifactMemoryMetric::events_oom_group_kill;
    case linux::CgroupMemoryV2Metric::events_local_low:
        return artifact::ArtifactMemoryMetric::events_local_low;
    case linux::CgroupMemoryV2Metric::events_local_high:
        return artifact::ArtifactMemoryMetric::events_local_high;
    case linux::CgroupMemoryV2Metric::events_local_max:
        return artifact::ArtifactMemoryMetric::events_local_max;
    case linux::CgroupMemoryV2Metric::events_local_oom:
        return artifact::ArtifactMemoryMetric::events_local_oom;
    case linux::CgroupMemoryV2Metric::events_local_oom_kill:
        return artifact::ArtifactMemoryMetric::events_local_oom_kill;
    case linux::CgroupMemoryV2Metric::events_local_oom_group_kill:
        return artifact::ArtifactMemoryMetric::events_local_oom_group_kill;
    case linux::CgroupMemoryV2Metric::stat_anonymous_bytes:
        return artifact::ArtifactMemoryMetric::stat_anonymous_bytes;
    case linux::CgroupMemoryV2Metric::stat_file_backed_bytes:
        return artifact::ArtifactMemoryMetric::stat_file_backed_bytes;
    case linux::CgroupMemoryV2Metric::stat_inactive_file_bytes:
        return artifact::ArtifactMemoryMetric::stat_inactive_file_bytes;
    case linux::CgroupMemoryV2Metric::stat_active_file_bytes:
        return artifact::ArtifactMemoryMetric::stat_active_file_bytes;
    case linux::CgroupMemoryV2Metric::stat_shmem_bytes:
        return artifact::ArtifactMemoryMetric::stat_shmem_bytes;
    case linux::CgroupMemoryV2Metric::stat_file_dirty_bytes:
        return artifact::ArtifactMemoryMetric::stat_file_dirty_bytes;
    case linux::CgroupMemoryV2Metric::stat_file_writeback_bytes:
        return artifact::ArtifactMemoryMetric::stat_file_writeback_bytes;
    case linux::CgroupMemoryV2Metric::stat_workingset_refault_anon:
        return artifact::ArtifactMemoryMetric::stat_workingset_refault_anon;
    case linux::CgroupMemoryV2Metric::stat_workingset_refault_file:
        return artifact::ArtifactMemoryMetric::stat_workingset_refault_file;
    case linux::CgroupMemoryV2Metric::stat_pgmajfault:
        return artifact::ArtifactMemoryMetric::stat_pgmajfault;
    case linux::CgroupMemoryV2Metric::swap_current_bytes:
        return artifact::ArtifactMemoryMetric::swap_current_bytes;
    case linux::CgroupMemoryV2Metric::swap_high_bytes:
        return artifact::ArtifactMemoryMetric::swap_high_bytes;
    case linux::CgroupMemoryV2Metric::swap_max_bytes:
        return artifact::ArtifactMemoryMetric::swap_max_bytes;
    case linux::CgroupMemoryV2Metric::swap_peak_bytes:
        return artifact::ArtifactMemoryMetric::swap_peak_bytes;
    case linux::CgroupMemoryV2Metric::swap_events_high:
        return artifact::ArtifactMemoryMetric::swap_events_high;
    case linux::CgroupMemoryV2Metric::swap_events_max:
        return artifact::ArtifactMemoryMetric::swap_events_max;
    case linux::CgroupMemoryV2Metric::swap_events_fail:
        return artifact::ArtifactMemoryMetric::swap_events_fail;
    case linux::CgroupMemoryV2Metric::psi_some:
        return artifact::ArtifactMemoryMetric::psi_some;
    case linux::CgroupMemoryV2Metric::psi_full:
        return artifact::ArtifactMemoryMetric::psi_full;
    }
    return std::nullopt;
}

std::optional<linux::CgroupMemoryV2Metric>
map_artifact_memory_metric(const artifact::ArtifactMemoryMetric metric) {
    switch (metric) {
    case artifact::ArtifactMemoryMetric::current_bytes:
        return linux::CgroupMemoryV2Metric::current_bytes;
    case artifact::ArtifactMemoryMetric::min_bytes:
        return linux::CgroupMemoryV2Metric::min_bytes;
    case artifact::ArtifactMemoryMetric::low_bytes:
        return linux::CgroupMemoryV2Metric::low_bytes;
    case artifact::ArtifactMemoryMetric::high_bytes:
        return linux::CgroupMemoryV2Metric::high_bytes;
    case artifact::ArtifactMemoryMetric::max_bytes:
        return linux::CgroupMemoryV2Metric::max_bytes;
    case artifact::ArtifactMemoryMetric::peak_bytes:
        return linux::CgroupMemoryV2Metric::peak_bytes;
    case artifact::ArtifactMemoryMetric::events_low:
        return linux::CgroupMemoryV2Metric::events_low;
    case artifact::ArtifactMemoryMetric::events_high:
        return linux::CgroupMemoryV2Metric::events_high;
    case artifact::ArtifactMemoryMetric::events_max:
        return linux::CgroupMemoryV2Metric::events_max;
    case artifact::ArtifactMemoryMetric::events_oom:
        return linux::CgroupMemoryV2Metric::events_oom;
    case artifact::ArtifactMemoryMetric::events_oom_kill:
        return linux::CgroupMemoryV2Metric::events_oom_kill;
    case artifact::ArtifactMemoryMetric::events_oom_group_kill:
        return linux::CgroupMemoryV2Metric::events_oom_group_kill;
    case artifact::ArtifactMemoryMetric::events_local_low:
        return linux::CgroupMemoryV2Metric::events_local_low;
    case artifact::ArtifactMemoryMetric::events_local_high:
        return linux::CgroupMemoryV2Metric::events_local_high;
    case artifact::ArtifactMemoryMetric::events_local_max:
        return linux::CgroupMemoryV2Metric::events_local_max;
    case artifact::ArtifactMemoryMetric::events_local_oom:
        return linux::CgroupMemoryV2Metric::events_local_oom;
    case artifact::ArtifactMemoryMetric::events_local_oom_kill:
        return linux::CgroupMemoryV2Metric::events_local_oom_kill;
    case artifact::ArtifactMemoryMetric::events_local_oom_group_kill:
        return linux::CgroupMemoryV2Metric::events_local_oom_group_kill;
    case artifact::ArtifactMemoryMetric::stat_anonymous_bytes:
        return linux::CgroupMemoryV2Metric::stat_anonymous_bytes;
    case artifact::ArtifactMemoryMetric::stat_file_backed_bytes:
        return linux::CgroupMemoryV2Metric::stat_file_backed_bytes;
    case artifact::ArtifactMemoryMetric::stat_inactive_file_bytes:
        return linux::CgroupMemoryV2Metric::stat_inactive_file_bytes;
    case artifact::ArtifactMemoryMetric::stat_active_file_bytes:
        return linux::CgroupMemoryV2Metric::stat_active_file_bytes;
    case artifact::ArtifactMemoryMetric::stat_shmem_bytes:
        return linux::CgroupMemoryV2Metric::stat_shmem_bytes;
    case artifact::ArtifactMemoryMetric::stat_file_dirty_bytes:
        return linux::CgroupMemoryV2Metric::stat_file_dirty_bytes;
    case artifact::ArtifactMemoryMetric::stat_file_writeback_bytes:
        return linux::CgroupMemoryV2Metric::stat_file_writeback_bytes;
    case artifact::ArtifactMemoryMetric::stat_workingset_refault_anon:
        return linux::CgroupMemoryV2Metric::stat_workingset_refault_anon;
    case artifact::ArtifactMemoryMetric::stat_workingset_refault_file:
        return linux::CgroupMemoryV2Metric::stat_workingset_refault_file;
    case artifact::ArtifactMemoryMetric::stat_pgmajfault:
        return linux::CgroupMemoryV2Metric::stat_pgmajfault;
    case artifact::ArtifactMemoryMetric::swap_current_bytes:
        return linux::CgroupMemoryV2Metric::swap_current_bytes;
    case artifact::ArtifactMemoryMetric::swap_high_bytes:
        return linux::CgroupMemoryV2Metric::swap_high_bytes;
    case artifact::ArtifactMemoryMetric::swap_max_bytes:
        return linux::CgroupMemoryV2Metric::swap_max_bytes;
    case artifact::ArtifactMemoryMetric::swap_peak_bytes:
        return linux::CgroupMemoryV2Metric::swap_peak_bytes;
    case artifact::ArtifactMemoryMetric::swap_events_high:
        return linux::CgroupMemoryV2Metric::swap_events_high;
    case artifact::ArtifactMemoryMetric::swap_events_max:
        return linux::CgroupMemoryV2Metric::swap_events_max;
    case artifact::ArtifactMemoryMetric::swap_events_fail:
        return linux::CgroupMemoryV2Metric::swap_events_fail;
    case artifact::ArtifactMemoryMetric::psi_some:
        return linux::CgroupMemoryV2Metric::psi_some;
    case artifact::ArtifactMemoryMetric::psi_full:
        return linux::CgroupMemoryV2Metric::psi_full;
    }
    return std::nullopt;
}

std::expected<SchemaV2MemoryModel, SchemaV2MemoryModelError>
map_cgroup_memory_v2_collection(const linux::CgroupMemoryV2Collection &collection) {
    SchemaV2MemoryModel model{};
    for (std::size_t metric_index{}; metric_index < linux::kCgroupMemoryV2MetricCount;
         ++metric_index) {
        const auto linux_metric = static_cast<linux::CgroupMemoryV2Metric>(metric_index);
        const auto artifact_metric = map_cgroup_memory_v2_metric(linux_metric);
        if (!artifact_metric.has_value())
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
        const auto linux_source = linux::cgroup_memory_v2_metric_source(linux_metric);
        const auto artifact_source = map_cgroup_memory_v2_source(linux_source);
        if (!artifact_source.has_value() ||
            artifact::artifact_memory_metric_source(*artifact_metric) != artifact_source ||
            artifact::artifact_memory_metric_accepts_unlimited(*artifact_metric) !=
                linux::cgroup_memory_v2_metric_accepts_unlimited(linux_metric))
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);

        const auto &source_state = collection.at(linux_source);
        const auto &value = collection.at(linux_metric);
        if (std::holds_alternative<linux::CgroupMemoryV2SourceAvailable>(source_state)) {
            if (!value.has_value()) {
                model.signals[index(*artifact_metric)] =
                    evidence::ArtifactMemoryMetricNotExposed{.metric = *artifact_metric};
                continue;
            }
            const auto mapped_value = map_metric_value(linux_metric, *value);
            if (!mapped_value.has_value())
                return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
            model.signals[index(*artifact_metric)] = *mapped_value;
            continue;
        }
        if (value.has_value())
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
        if (std::holds_alternative<linux::CgroupMemoryV2SourceNotExposed>(source_state)) {
            model.signals[index(*artifact_metric)] =
                evidence::ArtifactMemoryMetricNotExposed{.metric = *artifact_metric};
            continue;
        }
        const auto *unavailable =
            std::get_if<linux::CgroupMemoryV2SourceUnavailable>(&source_state);
        if (unavailable == nullptr)
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
        const auto code = map_cgroup_memory_v2_unavailable_source_code(unavailable->code);
        if (!code.has_value())
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
        model.signals[index(*artifact_metric)] =
            evidence::ArtifactMemoryMetricUnavailable{.source = *artifact_source};
    }

    for (std::size_t source_index{}; source_index < linux::kCgroupMemoryV2SourceCount;
         ++source_index) {
        const auto linux_source = static_cast<linux::CgroupMemoryV2Source>(source_index);
        const auto artifact_source = map_cgroup_memory_v2_source(linux_source);
        if (!artifact_source.has_value())
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
        if (const auto *unavailable =
                std::get_if<linux::CgroupMemoryV2SourceUnavailable>(&collection.at(linux_source))) {
            const auto code = map_cgroup_memory_v2_unavailable_source_code(unavailable->code);
            if (!code.has_value())
                return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
            model.unavailable_sources.push_back({
                .source = *artifact_source,
                .code = *code,
                .detail =
                    std::string{artifact::artifact_unavailable_source_canonical_detail(*code)},
            });
        }
    }
    for (std::size_t metric_index{}; metric_index < linux::kCgroupMemoryV2MetricCount;
         ++metric_index) {
        const auto artifact_metric =
            map_cgroup_memory_v2_metric(static_cast<linux::CgroupMemoryV2Metric>(metric_index));
        if (!artifact_metric.has_value())
            return std::unexpected(SchemaV2MemoryModelError::invalid_linux_collection);
        if (std::holds_alternative<evidence::ArtifactMemoryMetricNotExposed>(
                model.signals[index(*artifact_metric)]))
            model.not_exposed_metrics.push_back(*artifact_metric);
    }
    return model;
}

} // namespace memoptima::sampling::detail

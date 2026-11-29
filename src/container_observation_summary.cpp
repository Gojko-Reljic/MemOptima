#include <memoptima/container_observation_summary.hpp>

#include <utility>

namespace memoptima {
namespace {

[[nodiscard]] bool has_error(const std::vector<CgroupMetricReadError> &errors,
                             const CgroupMetricReadError &candidate) {
    for (const CgroupMetricReadError &error : errors) {
        if (error.code == candidate.code && error.source_name == candidate.source_name &&
            error.detail == candidate.detail) {
            return true;
        }
    }
    return false;
}

template <typename Value>
void append_unavailable_metric(std::vector<CgroupMetricReadError> &errors,
                               const CgroupMetric<Value> &metric) {
    if (!metric.has_value() && !has_error(errors, metric.error())) {
        errors.push_back(metric.error());
    }
}

[[nodiscard]] ContainerBoundaryState evaluate_above_high(const CgroupMemorySnapshot &memory) {
    if (!memory.current_memory.has_value() || !memory.limits.high.has_value())
        return ContainerBoundaryState::unknown;
    if (!memory.limits.high->has_value())
        return ContainerBoundaryState::no_boundary;
    return *memory.current_memory >= **memory.limits.high ? ContainerBoundaryState::above
                                                          : ContainerBoundaryState::not_above;
}

[[nodiscard]] ContainerObservationEvidenceStatus
evaluate_evidence_status(const CgroupMemorySnapshot &memory,
                         const std::vector<CgroupMetricReadError> &unavailable_core_metrics) {
    if (!memory.current_memory.has_value() && !memory.events.oom.has_value() &&
        !memory.events.oom_kill.has_value()) {
        return ContainerObservationEvidenceStatus::insufficient;
    }
    return unavailable_core_metrics.empty() ? ContainerObservationEvidenceStatus::complete
                                            : ContainerObservationEvidenceStatus::partial;
}

} // namespace

ContainerObservationSummary
summarize_docker_container_observation(const DockerContainerMemorySnapshot &container) {
    const CgroupMemorySnapshot &memory = container.memory;
    std::vector<CgroupMetricReadError> unavailable_core_metrics;
    append_unavailable_metric(unavailable_core_metrics, memory.current_memory);
    append_unavailable_metric(unavailable_core_metrics, memory.limits.high);
    append_unavailable_metric(unavailable_core_metrics, memory.limits.maximum);
    append_unavailable_metric(unavailable_core_metrics, memory.events.high);
    append_unavailable_metric(unavailable_core_metrics, memory.events.maximum);
    append_unavailable_metric(unavailable_core_metrics, memory.events.oom);
    append_unavailable_metric(unavailable_core_metrics, memory.events.oom_kill);

    std::vector<CgroupMetricReadError> unavailable_context_metrics;
    append_unavailable_metric(unavailable_context_metrics, memory.composition.anonymous);
    append_unavailable_metric(unavailable_context_metrics, memory.composition.file_backed);
    append_unavailable_metric(unavailable_context_metrics, memory.current_swap);
    append_unavailable_metric(unavailable_context_metrics, memory.pressure.some);
    append_unavailable_metric(unavailable_context_metrics, memory.pressure.full);

    return {
        .container_id = container.container_id,
        .cgroup_path = container.cgroup_path,
        .memory = memory,
        .above_high = evaluate_above_high(memory),
        .evidence_status = evaluate_evidence_status(memory, unavailable_core_metrics),
        .unavailable_core_metrics = std::move(unavailable_core_metrics),
        .unavailable_context_metrics = std::move(unavailable_context_metrics),
    };
}

ContainerObservationScanResult
summarize_docker_container_observations(const DockerContainerScanResult &scan_result) {
    std::vector<ContainerObservationSummary> containers;
    containers.reserve(scan_result.containers.size());
    for (const DockerContainerMemorySnapshot &container : scan_result.containers) {
        containers.push_back(summarize_docker_container_observation(container));
    }

    return {
        .containers = std::move(containers),
        .skipped_container_count = scan_result.skipped_container_count,
        .warnings = scan_result.warnings,
    };
}

} // namespace memoptima

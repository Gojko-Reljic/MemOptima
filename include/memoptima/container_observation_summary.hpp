#pragma once

#include <memoptima/docker_container_memory_snapshot.hpp>

#include <cstddef>
#include <filesystem>
#include <vector>

namespace memoptima {

enum class ContainerBoundaryState {
    above,
    not_above,
    no_boundary,
    unknown,
};

enum class ContainerObservationEvidenceStatus {
    complete,
    partial,
    insufficient,
};

// Neutral live observations derived from one Docker cgroup snapshot. This type deliberately
// contains no risk, severity, finding, recommendation, or historical-interval interpretation.
struct ContainerObservationSummary {
    DockerContainerId container_id;
    // Cgroup names originate outside the process and must be escaped before terminal output.
    std::filesystem::path cgroup_path;
    CgroupMemorySnapshot memory;

    ContainerBoundaryState above_high;
    ContainerObservationEvidenceStatus evidence_status;
    std::vector<CgroupMetricReadError> unavailable_core_metrics;
    std::vector<CgroupMetricReadError> unavailable_context_metrics;
};

// Keeps discovery diagnostics beside neutral observations so presentation does not hide them.
struct ContainerObservationScanResult {
    std::vector<ContainerObservationSummary> containers;
    std::size_t skipped_container_count;
    std::vector<DockerContainerScanWarning> warnings;
};

[[nodiscard]] ContainerObservationSummary
summarize_docker_container_observation(const DockerContainerMemorySnapshot &container);

[[nodiscard]] ContainerObservationScanResult
summarize_docker_container_observations(const DockerContainerScanResult &scan_result);

} // namespace memoptima

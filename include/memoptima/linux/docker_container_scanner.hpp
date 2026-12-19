#pragma once

#include <memoptima/docker_container_memory_snapshot.hpp>
#include <memoptima/linux/cgroup_memory_v2_collection.hpp>
#include <memoptima/linux/cgroup_v2_capability_checker.hpp>

#include <expected>
#include <vector>

namespace memoptima::linux {

struct DockerContainerSnapshotV2 {
    DockerContainerId container_id;
    std::filesystem::path cgroup_path;
    CgroupMemoryV2Collection memory;
};

struct DockerContainerScanResultV2 {
    std::vector<DockerContainerSnapshotV2> containers;
    std::size_t invalid_container_id_entry_count{};
    std::size_t container_limit_omitted_entry_count{};
    std::vector<DockerContainerScanWarning> warnings;
};

// Source failures remain in the collection. Only an invalid relative path fails the scan.
[[nodiscard]] std::expected<DockerContainerScanResultV2, CgroupMemoryV2PathError>
scan_rootful_docker_containers_v2(const CgroupV2Environment &environment);

[[nodiscard]] DockerContainerScanResult
scan_rootful_docker_containers(const CgroupV2Environment &environment);

} // namespace memoptima::linux

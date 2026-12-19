#pragma once

#include <memoptima/linux/docker_container_scanner.hpp>

#include <filesystem>

namespace memoptima::linux::detail {

[[nodiscard]] std::expected<DockerContainerScanResultV2, CgroupMemoryV2PathError>
scan_rootful_docker_containers_v2_from_root(const std::filesystem::path &cgroup_root);

[[nodiscard]] DockerContainerScanResult
scan_rootful_docker_containers_from_root(const std::filesystem::path &cgroup_root);

} // namespace memoptima::linux::detail

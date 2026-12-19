#include <memoptima/linux/docker_container_scanner.hpp>
#include <memoptima/sampling/output_contract.hpp>

#include "linux/cgroup_v2/cgroup_memory_reader_impl.hpp"
#include "linux/cgroup_v2/docker_container_scanner_impl.hpp"

#include <array>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace memoptima::linux::detail {
namespace {

enum class DockerCgroupLayout {
    cgroupfs,
    systemd,
};

struct DockerCgroupLocation {
    std::string_view relative_parent_path;
    DockerCgroupLayout layout;
};

struct SkippedEntries {
    std::size_t invalid_ids{};
    std::size_t omitted_at_limit{};
};

struct DiscoveredContainer {
    DockerContainerId container_id;
    std::filesystem::path relative_cgroup_path;
    DockerCgroupLayout layout;
};

constexpr std::array kDockerCgroupLocations{
    DockerCgroupLocation{"docker", DockerCgroupLayout::cgroupfs},
    DockerCgroupLocation{"system.slice", DockerCgroupLayout::systemd},
};

[[nodiscard]] bool is_systemd_container_directory(std::string_view name) noexcept {
    constexpr std::string_view prefix{"docker-"};
    constexpr std::string_view suffix{".scope"};
    return name.starts_with(prefix) && name.ends_with(suffix) &&
           name.size() > prefix.size() + suffix.size();
}

[[nodiscard]] std::string_view systemd_container_id_text(std::string_view name) noexcept {
    constexpr std::string_view prefix{"docker-"};
    constexpr std::string_view suffix{".scope"};
    return name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
}

[[nodiscard]] bool is_higher_priority(DockerCgroupLayout layout,
                                      DockerCgroupLayout other_layout) noexcept {
    // systemd is Docker's current standard layout; prefer it deterministically when both exist.
    return layout == DockerCgroupLayout::systemd && other_layout == DockerCgroupLayout::cgroupfs;
}

[[nodiscard]] DockerContainerScanWarning make_warning(DockerContainerScanWarningCode code,
                                                      const std::filesystem::path &path,
                                                      std::string detail) {
    return {.code = code, .cgroup_path = path, .detail = std::move(detail)};
}

void append_warning(std::vector<DockerContainerScanWarning> &warnings,
                    DockerContainerScanWarning warning) {
    const std::size_t maximum_ordinary_warnings =
        sampling::kSamplingMaximumDiscoveryWarningsPerSample - 1U;
    if (warnings.size() < maximum_ordinary_warnings) {
        warnings.push_back(std::move(warning));
        return;
    }
    if (warnings.size() == maximum_ordinary_warnings) {
        warnings.push_back(make_warning(
            DockerContainerScanWarningCode::discovery_warnings_truncated, warning.cgroup_path,
            "Further Docker cgroup discovery warnings were omitted."));
    }
}

void add_candidate(const std::filesystem::path &cgroup_root,
                   const std::filesystem::path &relative_cgroup_path, DockerCgroupLayout layout,
                   std::string_view container_id_text,
                   std::map<std::string, DiscoveredContainer> &containers, SkippedEntries &skipped,
                   std::vector<DockerContainerScanWarning> &warnings) {
    const std::filesystem::path absolute_cgroup_path = cgroup_root / relative_cgroup_path;
    auto container_id = DockerContainerId::parse(container_id_text);
    if (!container_id.has_value()) {
        ++skipped.invalid_ids;
        append_warning(
            warnings,
            make_warning(DockerContainerScanWarningCode::invalid_container_identifier,
                         absolute_cgroup_path,
                         "Skipping cgroup directory because its Docker container ID is invalid: " +
                             container_id.error().detail));
        return;
    }
    const auto existing = containers.find(container_id->value());
    if (existing == containers.end()) {
        if (containers.size() < sampling::kSamplingMaximumContainersPerSample) {
            const std::string normalized_id = container_id->value();
            containers.emplace(normalized_id, DiscoveredContainer{std::move(*container_id),
                                                                  relative_cgroup_path, layout});
            return;
        }

        // Either this entry or the largest retained entry will be omitted.
        ++skipped.omitted_at_limit;
        const auto largest = std::prev(containers.end());
        if (container_id->value() < largest->first) {
            containers.erase(largest);
            const std::string normalized_id = container_id->value();
            containers.emplace(normalized_id, DiscoveredContainer{std::move(*container_id),
                                                                  relative_cgroup_path, layout});
        }
        return;
    }

    append_warning(
        warnings,
        make_warning(
            DockerContainerScanWarningCode::duplicate_container_identifier, absolute_cgroup_path,
            "The Docker container ID is present in more than one standard cgroup location."));
    if (is_higher_priority(layout, existing->second.layout)) {
        existing->second =
            DiscoveredContainer{std::move(*container_id), relative_cgroup_path, layout};
    }
}

void scan_location(const std::filesystem::path &cgroup_root, const DockerCgroupLocation &location,
                   std::map<std::string, DiscoveredContainer> &containers, SkippedEntries &skipped,
                   std::vector<DockerContainerScanWarning> &warnings, bool &found_layout) {
    const std::filesystem::path relative_parent_path{location.relative_parent_path};
    const std::filesystem::path absolute_parent_path = cgroup_root / relative_parent_path;
    std::error_code error;
    const bool exists = std::filesystem::exists(absolute_parent_path, error);
    if (error) {
        append_warning(
            warnings,
            make_warning(DockerContainerScanWarningCode::cgroup_directory_open_failed,
                         absolute_parent_path,
                         "Unable to check the Docker cgroup directory: " + error.message()));
        return;
    }
    if (!exists) {
        return;
    }

    found_layout = true;
    std::filesystem::directory_iterator iterator{absolute_parent_path, error};
    if (error) {
        append_warning(
            warnings,
            make_warning(DockerContainerScanWarningCode::cgroup_directory_open_failed,
                         absolute_parent_path,
                         "Unable to open the Docker cgroup directory: " + error.message()));
        return;
    }

    const std::filesystem::directory_iterator end;
    while (iterator != end) {
        const std::filesystem::directory_entry entry = *iterator;
        const std::filesystem::path &entry_path = entry.path();
        std::error_code entry_error;
        const bool is_directory = entry.is_directory(entry_error);
        if (entry_error) {
            append_warning(
                warnings, make_warning(DockerContainerScanWarningCode::cgroup_directory_read_failed,
                                       entry_path,
                                       "Unable to inspect a Docker cgroup directory entry: " +
                                           entry_error.message()));
        } else if (is_directory) {
            const std::string name = entry.path().filename().string();
            if (location.layout == DockerCgroupLayout::systemd) {
                if (is_systemd_container_directory(name)) {
                    add_candidate(cgroup_root, relative_parent_path / name, location.layout,
                                  systemd_container_id_text(name), containers, skipped, warnings);
                }
            } else {
                add_candidate(cgroup_root, relative_parent_path / name, location.layout, name,
                              containers, skipped, warnings);
            }
        }

        iterator.increment(error);
        if (error) {
            append_warning(
                warnings, make_warning(DockerContainerScanWarningCode::cgroup_directory_read_failed,
                                       absolute_parent_path,
                                       "Unable to continue reading the Docker cgroup directory: " +
                                           error.message()));
            break;
        }
    }
}

struct Discovery {
    std::map<std::string, DiscoveredContainer> containers;
    SkippedEntries skipped;
    std::vector<DockerContainerScanWarning> warnings;
};

Discovery discover(const std::filesystem::path &cgroup_root) {
    Discovery result;
    auto &[discovered, skipped, warnings] = result;
    bool found_layout{};

    for (const DockerCgroupLocation &location : kDockerCgroupLocations) {
        scan_location(cgroup_root, location, discovered, skipped, warnings, found_layout);
    }

    if (!found_layout) {
        append_warning(warnings,
                       make_warning(DockerContainerScanWarningCode::docker_cgroup_layout_not_found,
                                    cgroup_root,
                                    "No standard rootful Docker cgroup v2 layout was found."));
    }

    return result;
}

} // namespace

std::expected<DockerContainerScanResultV2, CgroupMemoryV2PathError>
scan_rootful_docker_containers_v2_from_root(const std::filesystem::path &cgroup_root) {
    auto [discovered, skipped, warnings] = discover(cgroup_root);
    DockerContainerScanResultV2 result{.containers = {},
                                       .invalid_container_id_entry_count = skipped.invalid_ids,
                                       .container_limit_omitted_entry_count =
                                           skipped.omitted_at_limit,
                                       .warnings = std::move(warnings)};
    result.containers.reserve(discovered.size());
    for (const auto &entry : discovered) {
        const auto &container = entry.second;
        auto memory = collect_cgroup_memory_v2(cgroup_root, container.relative_cgroup_path);
        if (!memory.has_value())
            return std::unexpected(memory.error());
        result.containers.push_back(
            {container.container_id, cgroup_root / container.relative_cgroup_path, *memory});
    }
    return result;
}

DockerContainerScanResult
scan_rootful_docker_containers_from_root(const std::filesystem::path &cgroup_root) {
    auto [discovered, skipped, warnings] = discover(cgroup_root);
    std::vector<DockerContainerMemorySnapshot> containers;
    containers.reserve(discovered.size());
    for (const auto &entry : discovered) {
        const DiscoveredContainer &container = entry.second;
        containers.push_back({
            .container_id = container.container_id,
            .cgroup_path = cgroup_root / container.relative_cgroup_path,
            .memory =
                read_cgroup_memory_snapshot_from_root(cgroup_root, container.relative_cgroup_path),
        });
    }
    return {
        .containers = std::move(containers),
        .skipped_container_count = skipped.invalid_ids + skipped.omitted_at_limit,
        .warnings = std::move(warnings),
        .invalid_container_id_entry_count = skipped.invalid_ids,
        .container_limit_omitted_entry_count = skipped.omitted_at_limit,
    };
}

} // namespace memoptima::linux::detail

namespace memoptima::linux {

std::expected<DockerContainerScanResultV2, CgroupMemoryV2PathError>
scan_rootful_docker_containers_v2(const CgroupV2Environment &environment) {
    return detail::scan_rootful_docker_containers_v2_from_root(environment.cgroup_root());
}

DockerContainerScanResult scan_rootful_docker_containers(const CgroupV2Environment &environment) {
    return detail::scan_rootful_docker_containers_from_root(environment.cgroup_root());
}

} // namespace memoptima::linux

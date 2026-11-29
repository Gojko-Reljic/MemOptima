#include "cli/container_observations_formatter.hpp"
#include "cli/formatting.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace memoptima::cli {
namespace {

[[nodiscard]] std::string format_byte_metric(const CgroupByteMetric &metric) {
    return metric.has_value() ? format_bytes(*metric) : "N/A";
}

[[nodiscard]] std::string format_memory_limit(const CgroupMemoryLimitMetric &limit) {
    if (!limit.has_value())
        return "N/A";
    return limit->has_value() ? format_bytes(**limit) : "max";
}

[[nodiscard]] std::string format_maximum_utilization(const CgroupMemorySnapshot &memory) {
    if (!memory.current_memory.has_value() || !memory.limits.maximum.has_value() ||
        !memory.limits.maximum->has_value()) {
        return "N/A";
    }
    if (**memory.limits.maximum == 0U)
        return "N/A";
    const double percentage = static_cast<double>(*memory.current_memory) /
                              static_cast<double>(**memory.limits.maximum) * 100.0;
    return format_percentage(percentage, 1U);
}

[[nodiscard]] std::string_view boundary_state_name(ContainerBoundaryState state) noexcept {
    switch (state) {
    case ContainerBoundaryState::above:
        return "yes";
    case ContainerBoundaryState::not_above:
        return "no";
    case ContainerBoundaryState::no_boundary:
    case ContainerBoundaryState::unknown:
        return "N/A";
    }
    return "N/A";
}

[[nodiscard]] std::string format_event_metric(const CgroupEventMetric &metric) {
    return metric.has_value() ? std::to_string(*metric) : "N/A";
}

[[nodiscard]] std::string_view
evidence_status_name(ContainerObservationEvidenceStatus status) noexcept {
    switch (status) {
    case ContainerObservationEvidenceStatus::complete:
        return "complete";
    case ContainerObservationEvidenceStatus::partial:
        return "partial";
    case ContainerObservationEvidenceStatus::insufficient:
        return "insufficient";
    }
    return "insufficient";
}

} // namespace

std::string
format_container_observation_scan_result(const ContainerObservationScanResult &result,
                                         const std::string_view scan_observation_window) {
    if (result.containers.empty())
        return "No supported rootful Docker containers found.\n";

    std::vector<const ContainerObservationSummary *> ordered_containers;
    ordered_containers.reserve(result.containers.size());
    for (const ContainerObservationSummary &container : result.containers)
        ordered_containers.push_back(&container);
    std::ranges::sort(ordered_containers, [](const auto *left, const auto *right) {
        if (left->container_id.value() != right->container_id.value())
            return left->container_id.value() < right->container_id.value();
        return left->cgroup_path.string() < right->cgroup_path.string();
    });

    std::vector<std::string> identifiers;
    identifiers.reserve(ordered_containers.size());
    for (const ContainerObservationSummary *container : ordered_containers)
        identifiers.push_back(container->container_id.value());
    const std::vector<std::size_t> prefix_widths = unique_identifier_prefix_widths(identifiers);

    std::vector<std::vector<std::string>> rows;
    rows.reserve(ordered_containers.size());
    for (std::size_t index{}; index < ordered_containers.size(); ++index) {
        const ContainerObservationSummary &container = *ordered_containers[index];
        const CgroupMemorySnapshot &memory = container.memory;
        rows.push_back(
            {escape_terminal_text(container.container_id.value().substr(0U, prefix_widths[index])),
             format_byte_metric(memory.current_memory), format_memory_limit(memory.limits.maximum),
             format_maximum_utilization(memory),
             std::string{boundary_state_name(container.above_high)},
             format_event_metric(memory.events.oom_kill), format_event_metric(memory.events.oom),
             std::string{evidence_status_name(container.evidence_status)}});
    }

    std::string output{"Docker container observations\n"};
    output += scan_observation_window;
    output += "\n\n";
    output += render_table({"CONTAINER", "CURRENT", "MEMORY.MAX", "OF MAX", "ABOVE HIGH",
                            "OOM KILLS*", "OOM EVENTS*", "EVIDENCE"},
                           {TableColumnAlignment::left, TableColumnAlignment::right,
                            TableColumnAlignment::right, TableColumnAlignment::right,
                            TableColumnAlignment::left, TableColumnAlignment::right,
                            TableColumnAlignment::right, TableColumnAlignment::left},
                           rows);
    output += "\n* ";
    output += kCumulativeEventCounterNote;
    output += '\n';
    output += kNonAtomicReadNote;
    output += '\n';
    return output;
}

} // namespace memoptima::cli

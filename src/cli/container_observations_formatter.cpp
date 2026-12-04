#include "cli/container_observations_formatter.hpp"
#include "cli/formatting.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace memoptima::cli {
namespace {

constexpr std::array kColumns{
    TableColumn{"CONTAINER", TableColumnAlignment::left},
    TableColumn{"CURRENT", TableColumnAlignment::right},
    TableColumn{"MEMORY.MAX", TableColumnAlignment::right},
    TableColumn{"OF MAX", TableColumnAlignment::right},
    TableColumn{"ABOVE HIGH", TableColumnAlignment::left},
    TableColumn{"OOM KILLS*", TableColumnAlignment::right},
    TableColumn{"OOM EVENTS*", TableColumnAlignment::right},
    TableColumn{"EVIDENCE", TableColumnAlignment::left},
};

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
        !memory.limits.maximum->has_value() || **memory.limits.maximum == 0U)
        return "N/A";
    return format_percentage(static_cast<double>(*memory.current_memory) /
                                 static_cast<double>(**memory.limits.maximum) * 100.0,
                             1U);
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

[[nodiscard]] std::string format_limit_utilization(const CgroupMemorySnapshot &memory,
                                                   const CgroupMemoryLimitMetric &limit) {
    if (!memory.current_memory.has_value() || !limit.has_value() || !limit->has_value() ||
        **limit == 0U) {
        return "N/A";
    }
    return format_percentage(
        static_cast<double>(*memory.current_memory) / static_cast<double>(**limit) * 100.0, 1U);
}

[[nodiscard]] std::string format_pressure_line(const CgroupMetric<CgroupPressureLine> &line) {
    if (!line.has_value())
        return "N/A";
    return std::format("avg10={}, avg60={}, avg300={}, total={}",
                       format_percentage(line->average_10_seconds, 2U),
                       format_percentage(line->average_60_seconds, 2U),
                       format_percentage(line->average_300_seconds, 2U),
                       format_duration(line->total_microseconds));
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

[[nodiscard]] std::string_view event_description(std::string_view event_name) noexcept {
    if (event_name == "oom_kill") {
        return "Processes in this cgroup tree were killed by an OOM killer; the cause may be "
               "this cgroup's limit or host-wide memory pressure.";
    }
    if (event_name == "oom")
        return "Memory reclaim at the limit failed and an allocation could not be satisfied.";
    if (event_name == "max") {
        return "Usage reached memory.max and triggered reclaim; this can be normal at the "
               "limit.";
    }
    return "Processes were throttled or directed to reclaim memory above memory.high.";
}

void append_event(std::ostringstream &output, const std::string_view name,
                  const CgroupEventMetric &metric) {
    output << "  " << name << ":";
    const std::size_t padding = name.size() < 10U ? 10U - name.size() : 1U;
    output << std::string(padding, ' ') << format_event_metric(metric) << '\n'
           << "    " << event_description(name) << '\n';
}

void append_unavailable_metrics(std::ostringstream &output, const std::string_view heading,
                                const std::vector<CgroupMetricReadError> &errors) {
    if (errors.empty())
        return;
    output << "  " << heading << ":\n";
    for (const CgroupMetricReadError &error : errors) {
        output << "    " << escape_terminal_text(error.source_name) << ": "
               << escape_terminal_text(error.detail) << '\n';
    }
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
    output += render_table(kColumns, rows);
    output += "\n* ";
    output += kCumulativeEventCounterNote;
    output += '\n';
    output += kNonAtomicReadNote;
    output += '\n';
    return output;
}

std::string format_container_observation_detail(const ContainerObservationSummary &container,
                                                const std::string_view scan_observation_window) {
    const CgroupMemorySnapshot &memory = container.memory;
    std::ostringstream output;
    output << "Container\n"
           << "  ID:                  " << escape_terminal_text(container.container_id.value())
           << '\n'
           << "  Cgroup path:         " << escape_terminal_text(container.cgroup_path.string())
           << '\n'
           << "  " << scan_observation_window << "\n\n"
           << "Current boundary observations\n"
           << "  memory.current:      " << format_byte_metric(memory.current_memory) << '\n'
           << "  memory.high:         " << format_memory_limit(memory.limits.high) << '\n'
           << "  memory.max:          " << format_memory_limit(memory.limits.maximum) << '\n'
           << "  Of memory.high:      " << format_limit_utilization(memory, memory.limits.high)
           << '\n'
           << "  Of memory.max:       " << format_maximum_utilization(memory) << '\n'
           << "  Above memory.high:   " << boundary_state_name(container.above_high) << '\n'
           << "  " << kNonAtomicReadNote << "\n\n"
           << "Cumulative event history\n"
           << "  " << kCumulativeEventCounterNote << '\n';
    append_event(output, "oom_kill", memory.events.oom_kill);
    append_event(output, "oom", memory.events.oom);
    append_event(output, "max", memory.events.maximum);
    append_event(output, "high", memory.events.high);

    output << "\nContext\n"
           << "  PSI some (smoothed averages): " << format_pressure_line(memory.pressure.some)
           << '\n'
           << "  PSI full (smoothed averages): " << format_pressure_line(memory.pressure.full)
           << '\n'
           << "  " << kPsiAverageNote << '\n'
           << "  " << kPsiTotalNote << '\n'
           << "  swap.current:        " << format_byte_metric(memory.current_swap) << '\n'
           << "  anon:                " << format_byte_metric(memory.composition.anonymous) << '\n'
           << "  file:                " << format_byte_metric(memory.composition.file_backed)
           << '\n'
           << "  File-backed memory includes filesystem cache, tmpfs, and shared memory.\n\n"
           << "Evidence availability\n"
           << "  Status:              " << evidence_status_name(container.evidence_status) << '\n';
    append_unavailable_metrics(output, "Unavailable core metrics",
                               container.unavailable_core_metrics);
    append_unavailable_metrics(output, "Unavailable context metrics",
                               container.unavailable_context_metrics);
    output << '\n'
           << "This report describes observed values and cumulative counters. It does not predict "
              "OOM events, diagnose a memory leak, or recommend a configuration change.\n";
    return output.str();
}

} // namespace memoptima::cli

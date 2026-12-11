#include "cli/containers_formatter.hpp"
#include "cli/formatting.hpp"

#include <cstdint>
#include <iomanip>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>

namespace memoptima::cli {
namespace {

constexpr int kContainerIdColumnWidth = 66;
constexpr int kCurrentMemoryColumnWidth = 14;
constexpr int kMemoryHighColumnWidth = 14;
constexpr int kMemoryMaxColumnWidth = 14;
constexpr int kOomKillsColumnWidth = 12;

[[nodiscard]] std::string format_byte_metric(const CgroupByteMetric &metric) {
    return metric ? format_bytes(*metric) : "N/A";
}

[[nodiscard]] std::string format_memory_limit(const CgroupMemoryLimitMetric &limit) {
    if (!limit.has_value()) {
        return "N/A";
    }
    return limit->has_value() ? format_bytes(**limit) : "max";
}

[[nodiscard]] std::string format_event_metric(const CgroupEventMetric &metric) {
    return metric ? std::to_string(*metric) : "N/A";
}

[[nodiscard]] std::string format_psi_some_average_10(const CgroupMemoryPressure &pressure) {
    if (!pressure.some.has_value()) {
        return "N/A";
    }

    return format_percentage(pressure.some->average_10_seconds, 2);
}

[[nodiscard]] std::string format_pressure_average(double average) {
    return format_percentage(average, 2);
}

[[nodiscard]] std::string format_pressure_total(std::uint64_t microseconds) {
    return format_duration(microseconds);
}

[[nodiscard]] std::string format_pressure_line(const CgroupMetric<CgroupPressureLine> &line) {
    if (!line.has_value()) {
        return "N/A";
    }

    std::ostringstream output;
    output << "avg10=" << format_pressure_average(line->average_10_seconds)
           << ", avg60=" << format_pressure_average(line->average_60_seconds)
           << ", avg300=" << format_pressure_average(line->average_300_seconds)
           << ", total=" << format_pressure_total(line->total_microseconds);
    return output.str();
}

using UnavailableDataKey = std::tuple<CgroupMetricReadErrorCode, std::string, std::string>;

void add_unavailable_metric(std::set<UnavailableDataKey> &unavailable_data,
                            const CgroupMetricReadError &error) {
    unavailable_data.emplace(error.code, error.source_name, error.detail);
}

template <typename Value>
void add_unavailable_metric(std::set<UnavailableDataKey> &unavailable_data,
                            const CgroupMetric<Value> &metric) {
    if (!metric.has_value()) {
        add_unavailable_metric(unavailable_data, metric.error());
    }
}

[[nodiscard]] std::set<UnavailableDataKey>
collect_unavailable_data(const CgroupMemorySnapshot &memory) {
    std::set<UnavailableDataKey> unavailable_data;
    add_unavailable_metric(unavailable_data, memory.current_memory);
    add_unavailable_metric(unavailable_data, memory.limits.high);
    add_unavailable_metric(unavailable_data, memory.limits.maximum);
    add_unavailable_metric(unavailable_data, memory.events.high);
    add_unavailable_metric(unavailable_data, memory.events.maximum);
    add_unavailable_metric(unavailable_data, memory.events.oom);
    add_unavailable_metric(unavailable_data, memory.events.oom_kill);
    add_unavailable_metric(unavailable_data, memory.composition.anonymous);
    add_unavailable_metric(unavailable_data, memory.composition.file_backed);
    add_unavailable_metric(unavailable_data, memory.current_swap);
    add_unavailable_metric(unavailable_data, memory.pressure.some);
    add_unavailable_metric(unavailable_data, memory.pressure.full);
    return unavailable_data;
}

} // namespace

std::string format_docker_container_scan_result(const DockerContainerScanResult &result) {
    if (result.containers.empty()) {
        return "No supported rootful Docker containers found.\n";
    }

    std::ostringstream output;
    output << "Docker container memory\n\n"
           << std::left << std::setw(kContainerIdColumnWidth) << "CONTAINER ID"
           << std::setw(kCurrentMemoryColumnWidth) << "CURRENT" << std::setw(kMemoryHighColumnWidth)
           << "MEMORY.HIGH" << std::setw(kMemoryMaxColumnWidth) << "MEMORY.MAX"
           << std::setw(kOomKillsColumnWidth) << "OOM KILLS*"
           << "PSI SOME AVG10**\n";

    for (const DockerContainerMemorySnapshot &container : result.containers) {
        const CgroupMemorySnapshot &memory = container.memory;
        output << std::left << std::setw(kContainerIdColumnWidth)
               << escape_terminal_text(container.container_id.value())
               << std::setw(kCurrentMemoryColumnWidth) << format_byte_metric(memory.current_memory)
               << std::setw(kMemoryHighColumnWidth) << format_memory_limit(memory.limits.high)
               << std::setw(kMemoryMaxColumnWidth) << format_memory_limit(memory.limits.maximum)
               << std::setw(kOomKillsColumnWidth) << format_event_metric(memory.events.oom_kill)
               << format_psi_some_average_10(memory.pressure) << '\n';
    }
    output << '\n'
           << "* " << kCumulativeEventCounterNote << '\n'
           << "** " << kPsiAverageNote << '\n';
    return output.str();
}

std::string format_docker_container_scan_warnings(const DockerContainerScanResult &result) {
    return format_docker_container_scan_warnings(result.skipped_container_count, result.warnings);
}

std::string
format_docker_container_scan_warnings(std::size_t skipped_container_count,
                                      const std::vector<DockerContainerScanWarning> &warnings) {
    std::ostringstream output;
    for (const DockerContainerScanWarning &warning : warnings) {
        output << "Warning: " << escape_terminal_text(warning.detail)
               << " Path: " << escape_terminal_text(warning.cgroup_path.string()) << '\n';
    }
    if (skipped_container_count != 0U) {
        output
            << "Warning: At least " << skipped_container_count
            << " Docker cgroup entries were not retained; displayed results may be incomplete.\n";
    }
    return output.str();
}

std::string format_docker_container_detail(const DockerContainerMemorySnapshot &container) {
    const CgroupMemorySnapshot &memory = container.memory;
    std::ostringstream output;
    output << "Container\n"
           << "  ID:                  " << escape_terminal_text(container.container_id.value())
           << '\n'
           << "  Cgroup path:         " << escape_terminal_text(container.cgroup_path.string())
           << "\n\n"
           << "Memory\n"
           << "  Current:             " << format_byte_metric(memory.current_memory) << '\n'
           << "  High:                " << format_memory_limit(memory.limits.high) << '\n'
           << "  Max:                 " << format_memory_limit(memory.limits.maximum) << "\n\n"
           << "Events\n"
           << "  " << kCumulativeEventCounterNote << '\n'
           << "  High:                " << format_event_metric(memory.events.high) << '\n'
           << "  Max:                 " << format_event_metric(memory.events.maximum) << '\n'
           << "  OOM:                 " << format_event_metric(memory.events.oom) << '\n'
           << "  OOM kills:           " << format_event_metric(memory.events.oom_kill) << "\n\n"
           << "Composition\n"
           << "  Anonymous:           " << format_byte_metric(memory.composition.anonymous) << '\n'
           << "  File-backed:         " << format_byte_metric(memory.composition.file_backed)
           << "\n\n"
           << "Swap\n"
           << "  Current:             " << format_byte_metric(memory.current_swap) << "\n\n"
           << "Memory pressure\n"
           << "  " << kPsiAverageNote << '\n'
           << "  " << kPsiTotalNote << '\n'
           << "  Some:                " << format_pressure_line(memory.pressure.some) << '\n'
           << "  Full:                " << format_pressure_line(memory.pressure.full) << '\n';

    const std::set<UnavailableDataKey> unavailable_data = collect_unavailable_data(memory);
    if (!unavailable_data.empty()) {
        output << "\nUnavailable data\n";
        for (const UnavailableDataKey &error : unavailable_data) {
            output << "  " << escape_terminal_text(std::get<1>(error)) << ": "
                   << escape_terminal_text(std::get<2>(error)) << '\n';
        }
    }
    return output.str();
}

} // namespace memoptima::cli

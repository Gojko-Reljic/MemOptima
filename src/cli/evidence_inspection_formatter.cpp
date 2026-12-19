#include "cli/evidence_inspection_formatter.hpp"

#include "cli/formatting.hpp"

#include <array>
#include <string>
#include <vector>

namespace memoptima::cli {
namespace {

constexpr std::array kCoverageColumns{
    TableColumn{"SIGNAL", TableColumnAlignment::left},
    TableColumn{"OBSERVED", TableColumnAlignment::right},
    TableColumn{"NOT EXPOSED", TableColumnAlignment::right},
    TableColumn{"UNAVAILABLE", TableColumnAlignment::right},
};

std::string format_coverage(const EvidenceInspectionSummaryV2 &summary) {
    std::vector<std::vector<std::string>> rows;
    rows.reserve(summary.signals.size());
    for (std::size_t i = 0; i < summary.signals.size(); ++i) {
        const auto metric = static_cast<artifact::ArtifactMemoryMetric>(i);
        const auto &counts = summary.signals[i];
        rows.push_back({std::string{artifact::artifact_memory_metric_name(metric)},
                        std::to_string(counts.observed), std::to_string(counts.not_exposed),
                        std::to_string(counts.unavailable)});
    }
    return render_table(kCoverageColumns, rows);
}

constexpr std::array kContainerColumns{
    TableColumn{"CONTAINER", TableColumnAlignment::left},
    TableColumn{"CGROUP PATH", TableColumnAlignment::left},
    TableColumn{"SAMPLES", TableColumnAlignment::right},
    TableColumn{"FIRST SEEN", TableColumnAlignment::left},
    TableColumn{"LAST SEEN", TableColumnAlignment::left},
    TableColumn{"UNAVAILABLE SAMPLES", TableColumnAlignment::right},
};
constexpr std::array kEventColumns{
    TableColumn{"CONTAINER", TableColumnAlignment::left},
    TableColumn{"CGROUP PATH", TableColumnAlignment::left},
    TableColumn{"OOM KILLS", TableColumnAlignment::right},
    TableColumn{"OOM EVENTS", TableColumnAlignment::right},
    TableColumn{"MAX EVENTS", TableColumnAlignment::right},
    TableColumn{"HIGH EVENTS", TableColumnAlignment::right},
    TableColumn{"INTERVALS", TableColumnAlignment::right},
    TableColumn{"RESETS", TableColumnAlignment::right},
};

std::string format_counter(const EvidenceInspectionEventCounterSummary &counter) {
    if (!counter.has_interval_evidence())
        return "N/A";
    return counter.lower_bound == 0U ? "0" : ">= " + std::to_string(counter.lower_bound);
}

struct IdentityCells {
    std::string container_id;
    std::string cgroup_path;
};

std::vector<IdentityCells>
format_identities(const std::vector<EvidenceInspectionContainerSummary> &containers) {
    std::vector<std::string> identifiers;
    identifiers.reserve(containers.size());
    for (const auto &container : containers)
        identifiers.push_back(container.container_id);
    const auto prefix_widths = unique_identifier_prefix_widths(identifiers);

    std::vector<IdentityCells> identities;
    identities.reserve(containers.size());
    for (std::size_t index{}; index < containers.size(); ++index) {
        identities.push_back({.container_id = escape_terminal_text(
                                  containers[index].container_id.substr(0U, prefix_widths[index])),
                              .cgroup_path = escape_terminal_text(containers[index].cgroup_path)});
    }
    return identities;
}

} // namespace

std::string format_evidence_inspection(const EvidenceInspectionSummary &summary) {
    std::string output{"Evidence artifact\n\n"};
    output += "Path: " + escape_terminal_text(summary.artifact_path.string()) + '\n';
    output += "Schema version: " + std::to_string(summary.schema_version) + '\n';
    output += "Application version: " + escape_terminal_text(summary.application_version) + '\n';
    output += "Requested samples: " + std::to_string(summary.requested_sample_count) + '\n';
    output += "Requested interval: " + summary.requested_interval_ms + " ms\n";
    output += "Completed samples: " + std::to_string(summary.completed_sample_count) + '\n';
    output += "Completion: " +
              (summary.incomplete ? std::string{"Incomplete"} : summary.terminal_outcome) + '\n';
    output += "Discovery warnings: " + std::to_string(summary.discovery_warning_count) + '\n';
    if (summary.schema_v2.has_value()) {
        output += "Invalid container ID entries: " +
                  std::to_string(summary.schema_v2->invalid_container_id_entry_count) + '\n';
        output += "Entries omitted at container limit: " +
                  std::to_string(summary.schema_v2->container_limit_omitted_entry_count) + "\n\n";
    } else
        output += "Skipped containers: " + std::to_string(summary.skipped_container_count) + "\n\n";
    output += "First capture: " +
              (summary.first_capture_at_utc.empty() ? std::string{"None"}
                                                    : summary.first_capture_at_utc) +
              '\n';
    output +=
        "Last capture: " +
        (summary.last_capture_at_utc.empty() ? std::string{"None"} : summary.last_capture_at_utc) +
        "\n\nContainers\n";

    if (summary.containers.empty()) {
        output += "  None\n";
    } else {
        const auto identities = format_identities(summary.containers);
        std::vector<std::vector<std::string>> container_rows;
        std::vector<std::vector<std::string>> event_rows;
        container_rows.reserve(summary.containers.size());
        event_rows.reserve(summary.containers.size());
        for (std::size_t index{}; index < summary.containers.size(); ++index) {
            const auto &container = summary.containers[index];
            const auto &identity = identities[index];
            container_rows.push_back({identity.container_id, identity.cgroup_path,
                                      std::to_string(container.samples_seen),
                                      container.first_seen_at_utc, container.last_seen_at_utc,
                                      std::to_string(container.unavailable_samples)});
            event_rows.push_back(
                {identity.container_id, identity.cgroup_path, format_counter(container.oom_kills),
                 format_counter(container.oom_events), format_counter(container.max_events),
                 format_counter(container.high_events),
                 std::to_string(container.complete_event_interval_count),
                 std::to_string(container.reset_observation_count)});
        }
        output += render_table(kContainerColumns, container_rows);
        output += "\nEvent observations during this session\n";
        output += render_table(kEventColumns, event_rows);
        output += "\n" + std::string{kEventObservationDescription} + '\n';
        output += std::string{kCompleteEventIntervalsDescription} + '\n';
        if (!summary.schema_v2.has_value())
            output += "\nThis artifact also contains embedded point-in-time assessments written "
                      "under the "
                      "legacy schema-v1 rules. They are not used as evidence and are not "
                      "summarized here.\n";
    }

    if (summary.schema_v2.has_value()) {
        output += "\nMemory signal coverage (container observations)\n";
        output += format_coverage(*summary.schema_v2);
    }

    if (summary.incomplete)
        output += "\nWarning: Incomplete: terminal session_end record is missing.\n";
    return output;
}

} // namespace memoptima::cli

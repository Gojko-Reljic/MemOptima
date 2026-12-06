#pragma once

#include <memoptima/utc_timestamp.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace memoptima::cli {

enum class TableColumnAlignment { left, right };

struct TableColumn {
    std::string_view header;
    TableColumnAlignment alignment;
};

inline constexpr std::string_view kCumulativeEventCounterDescription{
    "Cumulative since the container's cgroup was last created (typically the last container "
    "start). "
    "Event time is unknown. Counts include descendant cgroups."};
inline constexpr std::string_view kEventObservationDescription{
    "Lower bounds are summed across compatible consecutive samples. Events before the first "
    "observation are not included. A decrease indicates a recreated cgroup; its new value is "
    "counted as a lower bound. A container restart between samples can hide events from the "
    "previous cgroup. Counts include descendant cgroups."};
inline constexpr std::string_view kCompleteEventIntervalsDescription{
    "INTERVALS: intervals in which all four counters were available. An individual counter can be "
    "based on more intervals when another counter was unavailable."};

// Live cgroup counters and artifact-derived event lower bounds have different semantics.
inline constexpr std::string_view kCumulativeEventCounterNote{kCumulativeEventCounterDescription};
inline constexpr std::string_view kSessionEventLowerBoundNote{kEventObservationDescription};
inline constexpr std::string_view kPsiAverageNote{
    "Kernel-smoothed average, not a measurement of a specific interval."};
inline constexpr std::string_view kPsiTotalNote{
    "Cumulative stall time; a single observation does not provide interval pressure."};
inline constexpr std::string_view kNonAtomicReadNote{
    "Values are read separately and are not an atomic snapshot."};

struct ScanObservationWindow {
    std::chrono::system_clock::time_point started_at;
    std::chrono::system_clock::time_point completed_at;
};

[[nodiscard]] std::string format_bytes(std::uint64_t bytes);
[[nodiscard]] std::string format_percentage(double value, std::size_t decimal_places);
[[nodiscard]] std::string format_duration(std::uint64_t microseconds);
[[nodiscard]] std::string format_operational_duration(std::chrono::milliseconds duration);
// Describes the wall-clock interval that encloses one complete live Docker scan.
[[nodiscard]] std::expected<std::string, UtcTimestampFormatError>
format_scan_observation_window(ScanObservationWindow window);
[[nodiscard]] std::string escape_terminal_text(std::string_view value);

// Renders already escaped cells using byte widths. The caller handles an empty-result message.
[[nodiscard]] std::string render_table(std::span<const TableColumn> columns,
                                       const std::vector<std::vector<std::string>> &rows);

[[nodiscard]] std::vector<std::size_t>
unique_identifier_prefix_widths(std::span<const std::string> identifiers,
                                std::size_t minimum_width = 12U);

} // namespace memoptima::cli

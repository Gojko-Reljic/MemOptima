#include "cli/trends_formatter.hpp"

#include "cli/formatting.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <string_view>
#include <vector>

namespace memoptima::cli {
namespace {

const std::vector<std::string> kHeaders{"CONTAINER ID", "CGROUP PATH",   "EPOCH",
                                        "SAMPLES",      "WINDOW",        "QUALITY",
                                        "RATE",         "TIME TO LIMIT", "STATUS"};
const std::vector<TableColumnAlignment> kAlignments{
    TableColumnAlignment::left,  TableColumnAlignment::left,  TableColumnAlignment::right,
    TableColumnAlignment::right, TableColumnAlignment::right, TableColumnAlignment::left,
    TableColumnAlignment::right, TableColumnAlignment::right, TableColumnAlignment::left};
constexpr std::array<std::string_view, 5U> kRateUnits{"B", "KiB", "MiB", "GiB", "TiB"};
constexpr double kBytesPerUnit = 1024.0;

[[nodiscard]] std::string format_rate(const trends::TrendCurrentMemoryResult &current_memory) {
    if (!current_memory.growth_bytes_per_second.has_value())
        return "N/A";

    double display_value = *current_memory.growth_bytes_per_second;
    std::size_t unit_index{};
    while (std::abs(display_value) >= kBytesPerUnit && unit_index + 1U < kRateUnits.size()) {
        display_value /= kBytesPerUnit;
        ++unit_index;
    }

    // A value that prints as zero must not retain the IEEE-754 negative-zero sign.
    if (std::abs(display_value) < 0.005)
        display_value = 0.0;

    return std::format("{:+.2f} {}/s", display_value, kRateUnits[unit_index]);
}

[[nodiscard]] std::string format_quality(const trends::TrendEpochResult &epoch) {
    const auto base =
        epoch.quality == trends::TrendEvidenceQuality::continuous ? "continuous" : "sparse";
    return epoch.contains_incomplete_session ? std::format("{} (incomplete)", base)
                                             : std::string{base};
}

[[nodiscard]] std::string format_status(const trends::TrendEpochResult &epoch) {
    using enum trends::TrendTimeToLimitStatus;

    switch (epoch.time_to_limit.status) {
    case available:
        return "available";
    case rate_unavailable:
        switch (epoch.current_memory.rate_status) {
        case trends::TrendRateStatus::insufficient_observations:
            return "insufficient observations";
        case trends::TrendRateStatus::insufficient_duration:
            return "insufficient observation window";
        case trends::TrendRateStatus::available:
            return "insufficient observations";
        }
        break;
    case non_positive_growth:
        return "non-positive growth";
    case sparse_evidence:
        return "sparse evidence";
    case unlimited_maximum:
        return "unlimited memory.max";
    case unavailable_maximum:
        return "unavailable memory.max";
    case already_at_or_above_maximum:
        return "at or above memory.max";
    case duration_out_of_range:
        return "estimate out of range";
    }

    return "insufficient observations";
}

[[nodiscard]] std::string format_duration_milliseconds(std::uint64_t milliseconds) {
    constexpr auto kMaximumDuration =
        static_cast<std::uint64_t>(std::numeric_limits<std::chrono::milliseconds::rep>::max());
    if (milliseconds > kMaximumDuration)
        return "N/A";

    return format_operational_duration(
        std::chrono::milliseconds{static_cast<std::chrono::milliseconds::rep>(milliseconds)});
}

[[nodiscard]] std::string
format_time_to_limit(const trends::TrendTimeToLimitResult &time_to_limit) {
    return time_to_limit.estimated_duration_ms.has_value()
               ? format_duration_milliseconds(*time_to_limit.estimated_duration_ms)
               : "N/A";
}

} // namespace

std::string format_trend_analysis(const trends::TrendAnalysis &analysis) {
    if (analysis.epochs.empty())
        return "No container observation epochs found in manifest.\n";

    std::vector<std::string> identifiers;
    identifiers.reserve(analysis.epochs.size());
    for (const auto &epoch : analysis.epochs)
        identifiers.push_back(epoch.identity.container_id);
    const auto identifier_widths = unique_identifier_prefix_widths(identifiers);

    std::vector<std::vector<std::string>> rows;
    rows.reserve(analysis.epochs.size());

    for (std::size_t index{}; index < analysis.epochs.size(); ++index) {
        const auto &epoch = analysis.epochs[index];
        rows.push_back(
            {escape_terminal_text(epoch.identity.container_id.substr(0U, identifier_widths[index])),
             escape_terminal_text(epoch.identity.cgroup_path), std::to_string(epoch.epoch_index),
             std::to_string(epoch.observation_count),
             format_duration_milliseconds(epoch.observation_window_ms), format_quality(epoch),
             format_rate(epoch.current_memory), format_time_to_limit(epoch.time_to_limit),
             format_status(epoch)});
    }

    return render_table(kHeaders, kAlignments, rows);
}

} // namespace memoptima::cli

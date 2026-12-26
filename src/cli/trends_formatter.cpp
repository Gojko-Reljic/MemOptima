#include "cli/trends_formatter.hpp"

#include "cli/formatting.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <ostream>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

namespace memoptima::cli {
namespace {

constexpr std::array kColumns{
    TableColumn{"CONTAINER ID", TableColumnAlignment::left},
    TableColumn{"CGROUP PATH", TableColumnAlignment::left},
    TableColumn{"EPOCH", TableColumnAlignment::right},
    TableColumn{"SAMPLES", TableColumnAlignment::right},
    TableColumn{"WINDOW", TableColumnAlignment::right},
    TableColumn{"QUALITY", TableColumnAlignment::left},
    TableColumn{"RATE", TableColumnAlignment::right},
    TableColumn{"TIME TO LIMIT", TableColumnAlignment::right},
    TableColumn{"STATUS", TableColumnAlignment::left},
};
constexpr std::array<std::string_view, 5U> kRateUnits{"B", "KiB", "MiB", "GiB", "TiB"};
constexpr double kBytesPerUnit = 1024.0;

[[nodiscard]] std::string format_rate(std::optional<double> rate) {
    if (!rate.has_value())
        return "N/A";

    double display_value = *rate;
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

template <typename Epochs>
std::string format_table(const Epochs &epochs, std::vector<std::size_t> &widths) {
    if (epochs.empty())
        return "No container observation epochs found in manifest.\n";

    std::vector<std::string> identifiers;
    identifiers.reserve(epochs.size());
    for (const auto &epoch : epochs)
        identifiers.push_back(epoch.identity.container_id);
    widths = unique_identifier_prefix_widths(identifiers);

    std::vector<std::vector<std::string>> rows;
    rows.reserve(epochs.size());
    for (const auto &epoch : epochs) {
        rows.push_back(
            {escape_terminal_text(epoch.identity.container_id.substr(0U, widths.at(rows.size()))),
             escape_terminal_text(epoch.identity.cgroup_path), std::to_string(epoch.epoch_index),
             std::to_string(epoch.observation_count),
             format_duration_milliseconds(epoch.observation_window_ms), format_quality(epoch),
             format_rate(epoch.current_memory.growth_bytes_per_second),
             format_time_to_limit(epoch.time_to_limit), format_status(epoch)});
    }
    return render_table(kColumns, rows);
}

std::string_view spelling(trends::TrendSignalStatus value) {
    using enum trends::TrendSignalStatus;
    switch (value) {
    case absent_in_v1:
        return "absent_in_v1";
    case not_exposed:
        return "not_exposed";
    case unavailable:
        return "unavailable";
    case insufficient_observations:
        return "insufficient_observations";
    case insufficient_duration:
        return "insufficient_duration";
    case counter_reset:
        return "counter_reset";
    case invalid_interval:
        return "invalid_interval";
    case numeric_out_of_range:
        return "numeric_out_of_range";
    case available:
        return "available";
    }
    std::unreachable();
}

std::string_view spelling(trends::TrendSignalBreak value) {
    using enum trends::TrendSignalBreak;
    switch (value) {
    case none:
        return "none";
    case epoch_start:
        return "epoch_start";
    case session_change:
        return "session_change";
    case identity_absent:
        return "identity_absent";
    case sequence_gap:
        return "sequence_gap";
    case sparse_gap:
        return "sparse_gap";
    case absent_in_v1:
        return "absent_in_v1";
    case not_exposed:
        return "not_exposed";
    case unavailable:
        return "unavailable";
    }
    std::unreachable();
}

std::string timestamp(const std::optional<trends::TrendTimePoint> &at) {
    return at ? std::format("{:%FT%T}Z", *at) : "N/A";
}

void write_window(std::ostream &out, const trends::TrendSignalWindow &window) {
    out << std::format("  n={} first={} last={} elapsed_ms={} break={}\n", window.observation_count,
                       timestamp(window.first_at), timestamp(window.last_at), window.elapsed_ms,
                       spelling(window.break_reason));
}

void write_signal(std::ostream &out, std::string_view name, const trends::TrendGaugeResult &gauge) {
    out << std::format("{} rate={} status={} matched_current={} current_status={}\n", name,
                       format_rate(gauge.bytes_per_second), spelling(gauge.status),
                       format_rate(gauge.current_bytes_per_second), spelling(gauge.current_status));
    write_window(out, gauge.window);
}

void write_signal(std::ostream &out, std::string_view name,
                  const trends::TrendPressureResult &pressure) {
    if (pressure.delta_us && pressure.stall_percent) {
        out << std::format("{} delta_us={} stall={:.2f}% status={}\n", name, *pressure.delta_us,
                           *pressure.stall_percent, spelling(pressure.status));
    } else {
        out << std::format("{} delta_us=N/A stall=N/A status={}\n", name,
                           spelling(pressure.status));
    }
    write_window(out, pressure.window);
}

void write_signal(std::ostream &out, std::string_view name,
                  const trends::TrendCounterResult &counter) {
    out << std::format("{} delta_count={} status={}\n", name,
                       counter.delta_count ? std::to_string(*counter.delta_count) : "N/A",
                       spelling(counter.status));
    write_window(out, counter.window);
}

} // namespace

std::string format_trend_analysis(const trends::TrendAnalysis &analysis) {
    std::vector<std::size_t> widths;
    return format_table(analysis.epochs, widths);
}

void write_trend_signal_report(std::ostream &out, const trends::TrendSignalAnalysis &analysis) {
    out << "Sessions\n";
    for (std::size_t i = 0; i < analysis.sessions.size() && out; ++i) {
        const auto &session = analysis.sessions.at(i);
        out << std::format("session={} entry={} schema={} start={} interval_ms={} incomplete={}\n",
                           i + 1, session.manifest_index + 1, session.schema_version,
                           timestamp(session.started_at), session.requested_interval_ms,
                           session.incomplete ? "yes" : "no");
    }
    if (!out)
        return;
    std::vector<std::size_t> widths;
    const auto epochs = analysis.epochs | std::views::transform(&trends::TrendSignalEpoch::epoch);
    out << "\nMemory trends\n" << format_table(epochs, widths);
    if (!out || analysis.epochs.empty())
        return;

    out << "\nSignal details\n";
    for (std::size_t i = 0; i < analysis.epochs.size() && out; ++i) {
        const auto &row = analysis.epochs.at(i);
        const auto &identity = row.epoch.identity;
        if (i != 0)
            out << '\n';
        out << std::format("row={} id={} epoch={} session={} sample={}\n", i + 1,
                           escape_terminal_text(identity.container_id.substr(0, widths.at(i))),
                           row.epoch.epoch_index, row.session_index + 1, row.sample_sequence);
        out << "path=" << escape_terminal_text(identity.cgroup_path) << '\n';
        write_signal(out, "anonymous", row.anonymous);
        write_signal(out, "file_backed", row.file_backed);
        write_signal(out, "shmem", row.shmem);
        write_signal(out, "swap", row.swap);
        write_signal(out, "psi_some", row.psi_some);
        write_signal(out, "psi_full", row.psi_full);
        write_signal(out, "refault_anon", row.refault_anon);
        write_signal(out, "refault_file", row.refault_file);
        write_signal(out, "major_faults", row.major_faults);
    }
}

} // namespace memoptima::cli

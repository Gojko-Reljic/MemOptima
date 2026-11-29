#include "cli/forecast_evaluation_formatter.hpp"

#include "cli/formatting.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <map>
#include <sstream>
#include <string_view>
#include <vector>

namespace memoptima::cli {
namespace {

using forecast_evaluation::ForecastEvaluationClosureReason;
using forecast_evaluation::ForecastEvaluationRow;
using forecast_evaluation::ForecastEvaluationStatus;

const std::vector<std::string> kHeaders{"CONTAINER ID",      "CGROUP PATH",   "EPOCH", "HORIZON",
                                        "ORIGINS",           "MAE",           "BIAS",  "STATUS",
                                        "UNDERLYING STATUS", "CLOSURE REASON"};
const std::vector<TableColumnAlignment> kAlignments{
    TableColumnAlignment::left,  TableColumnAlignment::left,  TableColumnAlignment::right,
    TableColumnAlignment::right, TableColumnAlignment::right, TableColumnAlignment::right,
    TableColumnAlignment::right, TableColumnAlignment::left,  TableColumnAlignment::left,
    TableColumnAlignment::left};
constexpr std::array<std::string_view, 5U> kByteUnits{"B", "KiB", "MiB", "GiB", "TiB"};
constexpr double kBytesPerUnit = 1024.0;
using Row = std::vector<std::string>;

[[nodiscard]] std::string format_double_bytes(double bytes, bool signed_value = false) {
    double display_value = bytes;
    std::size_t unit_index{};
    while (std::abs(display_value) >= kBytesPerUnit && unit_index + 1U < kByteUnits.size()) {
        display_value /= kBytesPerUnit;
        ++unit_index;
    }
    if (std::abs(display_value) < 0.005)
        display_value = 0.0;
    return signed_value ? std::format("{:+.2f} {}", display_value, kByteUnits[unit_index])
                        : std::format("{:.2f} {}", display_value, kByteUnits[unit_index]);
}

[[nodiscard]] std::string format_optional_bytes(const std::optional<double> &value,
                                                bool signed_value = false) {
    return value ? format_double_bytes(*value, signed_value) : "N/A";
}

[[nodiscard]] std::string format_horizon(const std::optional<std::chrono::milliseconds> &horizon) {
    return horizon ? format_operational_duration(*horizon) : "N/A";
}

[[nodiscard]] std::string status_name(ForecastEvaluationStatus status) {
    using enum ForecastEvaluationStatus;
    switch (status) {
    case evaluated:
        return "evaluated";
    case excluded_incomplete_session:
        return "excluded incomplete session";
    case insufficient_observations:
        return "insufficient observations";
    case insufficient_observation_window:
        return "insufficient observation window";
    case container_not_observed_continuously:
        return "container not observed continuously";
    case historical_current_memory_unavailable:
        return "historical memory.current unavailable";
    case non_increasing_timestamps:
        return "non-increasing timestamps";
    case horizon_below_sampling_interval:
        return "horizon below sampling interval";
    case holdout_observation_unavailable:
        return "holdout observation unavailable";
    case insufficient_origins:
        return "insufficient origins";
    case numeric_result_unavailable:
        return "numeric result unavailable";
    case horizon_not_aligned_with_nominal_interval:
        return "horizon not aligned with nominal interval";
    }
    return "numeric result unavailable";
}

[[nodiscard]] std::string closure_reason_name(ForecastEvaluationClosureReason reason) {
    using enum ForecastEvaluationClosureReason;
    switch (reason) {
    case container_not_observed_continuously:
        return "container not observed continuously";
    case historical_current_memory_unavailable:
        return "historical memory.current unavailable";
    case non_increasing_timestamps:
        return "non-increasing timestamps";
    }
    return "non-increasing timestamps";
}

[[nodiscard]] Row format_row(const ForecastEvaluationRow &row) {
    return {escape_terminal_text(row.identity.container_id),
            escape_terminal_text(row.identity.cgroup_path),
            std::to_string(row.epoch_index),
            format_horizon(row.horizon),
            std::to_string(row.origin_count),
            format_optional_bytes(row.mean_absolute_error_bytes),
            format_optional_bytes(row.mean_signed_error_bytes, true),
            status_name(row.status),
            row.underlying_status ? status_name(*row.underlying_status) : "N/A",
            row.closure_reason ? closure_reason_name(*row.closure_reason) : "N/A"};
}

std::string format_summary(const forecast_evaluation::ForecastEvaluationSummary &summary) {
    std::ostringstream output;
    output << "Forecast evaluation\n\n"
           << "Evaluation rows:      " << summary.row_count << '\n'
           << "Evaluated epoch pairs:" << summary.evaluated_epoch_horizon_count << '\n';
    if (!summary.status_counts.empty()) {
        output << "\nStatus counts:\n";
        for (const auto &[status, count] : summary.status_counts)
            output << "  " << status_name(status) << ": " << count << '\n';
    }
    if (!summary.horizons.empty()) {
        output << "\nHorizon aggregates:\n";
        for (const auto &horizon : summary.horizons) {
            const auto relative =
                horizon.mean_epoch_relative_absolute_error
                    ? format_percentage(*horizon.mean_epoch_relative_absolute_error * 100.0, 2U)
                    : std::string{"N/A"};
            const auto skill =
                horizon.skill ? format_percentage(*horizon.skill * 100.0, 2U) : std::string{"N/A"};
            output << "  " << format_operational_duration(horizon.horizon)
                   << ": epochs=" << horizon.contributing_epoch_count
                   << ", MAE=" << format_optional_bytes(horizon.mean_epoch_absolute_error_bytes)
                   << ", persistence MAE="
                   << format_optional_bytes(horizon.mean_epoch_persistence_absolute_error_bytes)
                   << ", bias="
                   << format_optional_bytes(horizon.mean_epoch_signed_error_bytes, true)
                   << ", relative MAE=" << relative << ", skill=" << skill
                   << ", persistence exact/model exact="
                   << horizon.persistence_exact_model_exact_count
                   << ", persistence exact/model error="
                   << horizon.persistence_exact_model_error_count << '\n';
        }
    }
    output << '\n';
    return std::move(output).str();
}
} // namespace

std::string
format_forecast_evaluation(const forecast_evaluation::ForecastEvaluationReport &report) {
    if (report.rows.empty())
        return "No forecast evaluation epochs found in manifest.\n";
    std::vector<std::vector<std::string>> rows;
    rows.reserve(report.rows.size());
    for (const auto &row : report.rows)
        rows.push_back(format_row(row));
    return format_summary(report.summary) + render_table(kHeaders, kAlignments, rows);
}
} // namespace memoptima::cli

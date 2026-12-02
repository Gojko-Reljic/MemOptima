#pragma once

#include <memoptima/forecast_evaluation/forecast_evaluation_analyzer.hpp>

#include <expected>
#include <optional>

namespace memoptima::forecast_evaluation::detail {

struct EvaluatedMetrics {
    double mean_absolute_error_bytes;
    double mean_persistence_absolute_error_bytes;
    double mean_signed_error_bytes;
    double relative_mean_absolute_error;
};

// Returns an empty value for a non-evaluated row and an error when an evaluated row is incomplete.
[[nodiscard]] std::expected<std::optional<EvaluatedMetrics>, ForecastEvaluationAnalyzerError>
evaluated_metrics(const ForecastEvaluationRow &row);

} // namespace memoptima::forecast_evaluation::detail

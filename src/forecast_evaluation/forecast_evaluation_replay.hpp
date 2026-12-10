#pragma once

#include <memoptima/forecast_evaluation/forecast_evaluation_analyzer.hpp>
#include <memoptima/forecast_evaluation/forecast_evaluation_service.hpp>
#include <memoptima/trends/evidence_session_catalog.hpp>

#include <expected>
#include <filesystem>

namespace memoptima::forecast_evaluation::detail {

// Replays one cataloged artifact without exposing typed evidence internals publicly.
[[nodiscard]] std::expected<void, ForecastEvaluationError>
replay_forecast_evidence_session(const std::filesystem::path &manifest_directory,
                                 const trends::TrendEvidenceSession &session,
                                 ForecastEvaluationAnalyzer &analyzer);

} // namespace memoptima::forecast_evaluation::detail

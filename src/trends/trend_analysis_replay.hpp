#pragma once

#include <memoptima/trends/evidence_session_catalog.hpp>
#include <memoptima/trends/trend_analysis_service.hpp>

#include <expected>
#include <filesystem>

namespace memoptima::trends::detail {

// Replays one cataloged artifact without exposing typed evidence internals publicly.
[[nodiscard]] std::expected<void, TrendAnalysisError>
replay_trend_evidence_session(const std::filesystem::path &manifest_directory,
                              const TrendEvidenceSession &session, TrendAnalyzer &analyzer);

} // namespace memoptima::trends::detail

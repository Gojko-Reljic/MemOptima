#pragma once

#include <memoptima/evidence/artifact_manifest.hpp>
#include <memoptima/trends/trend_analyzer.hpp>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace memoptima::trends {

enum class TrendAnalysisErrorCode {
    catalog_failed,
    evidence_replay_failed,
    analyzer_failed,
};

struct TrendAnalysisError {
    TrendAnalysisErrorCode code;
    std::optional<std::filesystem::path> artifact_path;
    std::string detail;
};

// Creates a complete trend analysis from a manifest or returns one categorized failure.
[[nodiscard]] std::expected<TrendAnalysis, TrendAnalysisError>
analyze_trend_manifest(const evidence::ArtifactManifest &manifest);

} // namespace memoptima::trends

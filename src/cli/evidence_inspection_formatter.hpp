#pragma once

#include <memoptima/evidence_inspector.hpp>

#include <string>

namespace memoptima::cli {

// Formats validated evidence inspection data as the stable, neutral v0.11 CLI report.
[[nodiscard]] std::string format_evidence_inspection(const EvidenceInspectionSummary &summary);

} // namespace memoptima::cli

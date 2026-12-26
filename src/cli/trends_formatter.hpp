#pragma once

#include <memoptima/trends/trend_signal_analysis.hpp>

#include <iosfwd>
#include <string>

namespace memoptima::cli {

// Formats an already analyzed manifest as the stable, human-readable v0.7 trend table.
[[nodiscard]] std::string format_trend_analysis(const trends::TrendAnalysis &analysis);

// Stream completed session and epoch details. The caller checks the final flush.
void write_trend_signal_report(std::ostream &out, const trends::TrendSignalAnalysis &analysis);

} // namespace memoptima::cli

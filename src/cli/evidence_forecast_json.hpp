#pragma once

#include "json_writer.hpp"

#include <memoptima/forecast/evidence_forecast.hpp>

namespace memoptima::cli {

// ADR-095 derives the row bound from the artifact budget, across all samples.
inline constexpr std::uint64_t kForecastMaxRows = 536870912ULL / 189;
inline constexpr std::uint64_t kForecastJsonLimit = 24831 + kForecastMaxRows * 256;

[[nodiscard]] JsonWriter::Result
write_evidence_forecast_json(std::ostream &out, const forecast::EvidenceForecastSummary &summary,
                             std::uint64_t limit = kForecastJsonLimit) noexcept;

} // namespace memoptima::cli

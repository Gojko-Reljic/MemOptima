#pragma once

#include "json_writer.hpp"

#include <memoptima/evidence_inspector.hpp>

namespace memoptima::cli {

// ADR-096 budgets the fixed fields, identity rows and metric rows separately.
inline constexpr std::uint64_t kInspectionJsonLimit = 32768ULL + 4096ULL * 25600 + 37ULL * 256;

[[nodiscard]] JsonWriter::Result
write_evidence_inspection_json(std::ostream &out, const EvidenceInspectionSummary &summary,
                               std::uint64_t limit = kInspectionJsonLimit) noexcept;

} // namespace memoptima::cli

#pragma once

#include <memoptima/evidence_record_parser.hpp>

#include <expected>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace memoptima::detail {

// Keeps the accepted DOM private to artifact traversal while the public parser keeps its
// canonical-string result contract.
struct ValidatedEvidenceRecord {
    EvidenceRecordType type;
    nlohmann::ordered_json value;
};

[[nodiscard]] std::expected<ValidatedEvidenceRecord, std::vector<EvidenceValidationError>>
parse_validated_evidence_record(std::string_view line, std::uint64_t line_number);

} // namespace memoptima::detail

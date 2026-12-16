#pragma once
#include <memoptima/evidence/evidence_artifact_stream.hpp>

#include <memoptima/evidence_record_parser.hpp>

#include <expected>
#include <optional>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace memoptima::detail {

std::optional<std::uint64_t> unsigned_decimal(const nlohmann::ordered_json &value);
bool decode_v2_memory(const nlohmann::ordered_json &memory, evidence::ArtifactSchemaV2Memory &out);

// Keeps the accepted DOM private to artifact traversal while the public parser keeps its
// canonical-string result contract.
struct ValidatedEvidenceRecord {
    EvidenceRecordType type;
    nlohmann::ordered_json value;
    std::vector<evidence::ArtifactSchemaV2Memory> memory{};
};

[[nodiscard]] std::expected<ValidatedEvidenceRecord, std::vector<EvidenceValidationError>>
parse_validated_evidence_record(std::string_view line, std::uint64_t line_number,
                                bool allow_v2 = false);

} // namespace memoptima::detail

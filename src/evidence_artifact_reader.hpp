#pragma once
#include <memoptima/evidence/evidence_artifact_stream.hpp>

#define MEMOPTIMA_PRIVATE_EVIDENCE_ARTIFACT_READER 1

#include <memoptima/evidence_input_reader.hpp>
#include <memoptima/evidence_record_parser.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>

#include <nlohmann/json.hpp>

namespace memoptima::detail {

struct EvidenceArtifactRecord {
    std::uint64_t line_number;
    EvidenceRecordType type;
    // This reference is valid only for the duration of EvidenceArtifactRecordSink::consume.
    const nlohmann::ordered_json &value;
    std::span<const evidence::ArtifactSchemaV2Memory> memory{};
};

struct EvidenceArtifactTraversalResult {
    bool incomplete;
};

struct EvidenceArtifactTraversalError {
    std::string detail;
};

class EvidenceArtifactRecordSink {
  public:
    virtual ~EvidenceArtifactRecordSink() = default;
    virtual bool accepts_schema_v2() const noexcept { return false; }

    virtual std::expected<void, EvidenceArtifactTraversalError>
    consume(const EvidenceArtifactRecord &record) = 0;
};

// Traverses an already opened input so tests can exercise reader failures with small limits.
[[nodiscard]] std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse(EvidenceInputReader &input, EvidenceArtifactRecordSink &sink);

// Streams a strictly validated artifact and shares its lifecycle rules between independent
// consumers.
[[nodiscard]] std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse_evidence_artifact(const std::filesystem::path &path, EvidenceArtifactRecordSink &sink);

// Streams an artifact selected by a manifest without following symbolic links below its root.
[[nodiscard]] std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse_evidence_artifact_beneath(const std::filesystem::path &root,
                                   const std::filesystem::path &relative_path,
                                   EvidenceArtifactRecordSink &sink);

} // namespace memoptima::detail

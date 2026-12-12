#pragma once

#include "evidence_artifact_reader.hpp"

#include <memoptima/docker_container_memory_snapshot.hpp>
#include <memoptima/sampling/evidence_models.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace memoptima::detail {

struct TypedEvidenceSessionStart {
    std::uint64_t line_number;
    std::chrono::sys_time<std::chrono::milliseconds> started_at;
    std::string application_version;
    std::uint32_t requested_sample_count;
    std::uint64_t requested_interval_ms;
};

enum class TypedEvidenceMemoryLimitKind {
    finite,
    unlimited,
    unavailable,
};

struct TypedEvidenceMemoryLimit {
    TypedEvidenceMemoryLimitKind kind;
    std::uint64_t bytes{};
};

struct TypedEvidenceContainerObservation {
    DockerContainerId container_id;
    std::filesystem::path cgroup_path;
    std::optional<std::uint64_t> current_memory_bytes;
    TypedEvidenceMemoryLimit high_memory;
    TypedEvidenceMemoryLimit maximum_memory;
    std::optional<std::uint64_t> high_events;
    std::optional<std::uint64_t> max_events;
    std::optional<std::uint64_t> oom_events;
    std::optional<std::uint64_t> oom_kills;
};

struct TypedEvidenceSample {
    std::uint64_t line_number;
    std::uint32_t sequence;
    std::chrono::sys_time<std::chrono::milliseconds> captured_at;
    std::uint64_t skipped_container_count;
    std::uint32_t discovery_warning_count;
    std::vector<TypedEvidenceContainerObservation> containers;
};

struct TypedEvidenceSessionEnd {
    std::uint64_t line_number;
    sampling::SamplingSessionOutcome outcome;
    std::chrono::sys_time<std::chrono::milliseconds> ended_at;
};

class TypedEvidenceArtifactSink {
  public:
    virtual ~TypedEvidenceArtifactSink() = default;

    virtual std::expected<void, EvidenceArtifactTraversalError>
    consume(const TypedEvidenceSessionStart &start) = 0;
    virtual std::expected<void, EvidenceArtifactTraversalError>
    consume(const TypedEvidenceSample &sample) = 0;
    virtual std::expected<void, EvidenceArtifactTraversalError>
    consume(const TypedEvidenceSessionEnd &end) = 0;
};

// Streams schema-v1 evidence through the existing validator and exposes only the typed v0.7
// projection needed by cross-session trends.
[[nodiscard]] std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse_typed_evidence_artifact(const std::filesystem::path &path,
                                 TypedEvidenceArtifactSink &sink);

[[nodiscard]] std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse_typed_evidence_artifact_beneath(const std::filesystem::path &root,
                                         const std::filesystem::path &relative_path,
                                         TypedEvidenceArtifactSink &sink);

} // namespace memoptima::detail

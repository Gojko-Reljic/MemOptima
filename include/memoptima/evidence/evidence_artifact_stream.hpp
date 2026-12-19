#pragma once

#include <memoptima/evidence/container_identity.hpp>
#include <memoptima/evidence/schema_v2.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace memoptima::evidence {

struct ArtifactSessionStart {
    std::uint64_t line_number;
    std::chrono::sys_time<std::chrono::milliseconds> started_at;
    std::string started_at_utc;
    std::string application_version;
    std::uint32_t requested_sample_count;
    std::uint64_t requested_interval_ms;
    std::uint32_t schema_version{1};
};

enum class ArtifactMemoryLimitKind {
    finite,
    unlimited,
    unavailable,
};

struct ArtifactMemoryLimit {
    ArtifactMemoryLimitKind kind;
    std::uint64_t bytes{};
};

using ArtifactSchemaV2MemoryValue =
    std::variant<std::uint64_t, artifact::ArtifactFiniteOrUnlimitedMemoryLimit,
                 ArtifactPsiMeasurement>;
using ArtifactSchemaV2MemorySignal = ArtifactMemorySignal<ArtifactSchemaV2MemoryValue>;

// Index signals by ArtifactMemoryMetric. An observed limit retains its finite or unlimited
// kind. A null wire value retains its metric or source instead of becoming an observed zero.
struct ArtifactSchemaV2Memory {
    std::array<ArtifactSchemaV2MemorySignal,
               static_cast<std::size_t>(artifact::ArtifactMemoryMetric::psi_full) + 1U>
        signals;
    std::vector<artifact::ArtifactMemoryMetric> not_exposed_metrics;
    std::vector<ArtifactUnavailableSourceDiagnostic> unavailable_sources;
};

struct ArtifactContainerObservation {
    ContainerIdentity identity;
    std::optional<std::uint64_t> current_memory_bytes;
    ArtifactMemoryLimit high_memory;
    ArtifactMemoryLimit maximum_memory;
    std::optional<std::uint64_t> high_events;
    std::optional<std::uint64_t> max_events;
    std::optional<std::uint64_t> oom_events;
    std::optional<std::uint64_t> oom_kills;
    std::optional<ArtifactSchemaV2Memory> schema_v2_memory{};
};

struct ArtifactSample {
    std::uint64_t line_number;
    std::uint32_t sequence;
    std::chrono::sys_time<std::chrono::milliseconds> captured_at;
    std::string captured_at_utc;
    std::uint64_t skipped_container_count;
    std::uint32_t discovery_warning_count;
    std::vector<ArtifactContainerObservation> containers;
    std::optional<std::uint64_t> invalid_container_id_entry_count{};
    std::optional<std::uint64_t> container_limit_omitted_entry_count{};
};

enum class ArtifactSessionOutcome {
    completed,
    interrupted,
    failed,
};

struct ArtifactSessionEnd {
    std::uint64_t line_number;
    ArtifactSessionOutcome outcome;
    std::chrono::sys_time<std::chrono::milliseconds> ended_at;
};

struct ArtifactTraversalResult {
    bool incomplete;
};

struct ArtifactTraversalError {
    std::string detail;
};

class ArtifactSink {
  public:
    virtual ~ArtifactSink() = default;

    // Schema version 2 is opt-in until a consumer has declared and tested the signals it needs.
    // Existing sinks remain schema-version-1-only without an override.
    [[nodiscard]] virtual bool accepts_schema_v2() const noexcept { return false; }

    // Events are provisional until traversal returns successfully. A later
    // validation or I/O failure does not roll back callbacks already delivered to the sink.
    virtual std::expected<void, ArtifactTraversalError>
    consume(const ArtifactSessionStart &start) = 0;
    virtual std::expected<void, ArtifactTraversalError> consume(const ArtifactSample &sample) = 0;
    virtual std::expected<void, ArtifactTraversalError> consume(const ArtifactSessionEnd &end) = 0;
};

// Streams an artifact selected by a user-supplied path through the schema-neutral typed stream.
// It preserves the historical input-opening behavior for that path, including symbolic-link
// directory components and rejection of a symbolic-link final artifact component.
[[nodiscard]] std::expected<ArtifactTraversalResult, ArtifactTraversalError>
traverse_artifact(const std::filesystem::path &path, ArtifactSink &sink);

// Streams one artifact through the shared validator without following symbolic links
// below root. Callers must supply the artifact path relative to that trusted directory and commit
// durable sink effects only after this function returns successfully.
[[nodiscard]] std::expected<ArtifactTraversalResult, ArtifactTraversalError>
traverse_artifact_beneath(const std::filesystem::path &root,
                          const std::filesystem::path &relative_path, ArtifactSink &sink);

} // namespace memoptima::evidence

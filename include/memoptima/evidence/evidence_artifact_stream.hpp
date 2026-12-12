#pragma once

#include <chrono>
#include <compare>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace memoptima::evidence {

struct ContainerIdentity {
    std::string container_id;
    std::string cgroup_path;

    [[nodiscard]] auto operator<=>(const ContainerIdentity &) const = default;
};

struct ArtifactSessionStart {
    std::uint64_t line_number;
    std::chrono::sys_time<std::chrono::milliseconds> started_at;
    std::string started_at_utc;
    std::string application_version;
    std::uint32_t requested_sample_count;
    std::uint64_t requested_interval_ms;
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

struct ArtifactContainerObservation {
    ContainerIdentity identity;
    std::optional<std::uint64_t> current_memory_bytes;
    ArtifactMemoryLimit high_memory;
    ArtifactMemoryLimit maximum_memory;
    std::optional<std::uint64_t> high_events;
    std::optional<std::uint64_t> max_events;
    std::optional<std::uint64_t> oom_events;
    std::optional<std::uint64_t> oom_kills;
};

struct ArtifactSample {
    std::uint64_t line_number;
    std::uint32_t sequence;
    std::chrono::sys_time<std::chrono::milliseconds> captured_at;
    std::string captured_at_utc;
    std::uint64_t skipped_container_count;
    std::uint32_t discovery_warning_count;
    std::vector<ArtifactContainerObservation> containers;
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

// Streams one schema-v1 artifact through the shared validator without following symbolic links
// below root. Callers must supply the artifact path relative to that trusted directory and commit
// durable sink effects only after this function returns successfully.
[[nodiscard]] std::expected<ArtifactTraversalResult, ArtifactTraversalError>
traverse_artifact_beneath(const std::filesystem::path &root,
                          const std::filesystem::path &relative_path, ArtifactSink &sink);

} // namespace memoptima::evidence

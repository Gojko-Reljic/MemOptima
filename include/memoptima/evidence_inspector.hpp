#pragma once

#include <memoptima/artifact/schema_v2_vocabulary.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace memoptima {

// Lower-bound evidence for one memory.events counter across compatible consecutive samples.
struct EvidenceInspectionEventCounterSummary {
    // Meaningful only when compatible_interval_count is nonzero; otherwise the CLI renders N/A.
    std::uint64_t lower_bound{};
    std::uint32_t compatible_interval_count{};

    [[nodiscard]] bool has_interval_evidence() const noexcept {
        return compatible_interval_count != 0U;
    }

    [[nodiscard]] bool operator==(const EvidenceInspectionEventCounterSummary &) const = default;
};

struct EvidenceInspectionContainerSummary {
    // Normalized to lower-case; together with cgroup_path this is the inspection identity.
    std::string container_id;
    // Untrusted artifact text; callers must escape it before terminal output.
    std::string cgroup_path;
    std::uint32_t samples_seen;
    std::string first_seen_at_utc;
    std::string last_seen_at_utc;
    // Counts samples missing memory.current or one of the four event counters used by this report.
    std::uint32_t unavailable_samples;

    EvidenceInspectionEventCounterSummary oom_kills;   // memory.events.oom_kill
    EvidenceInspectionEventCounterSummary oom_events;  // memory.events.oom
    EvidenceInspectionEventCounterSummary max_events;  // memory.events.max
    EvidenceInspectionEventCounterSummary high_events; // memory.events.high
    std::uint32_t complete_event_interval_count{};
    std::uint32_t reset_observation_count{};
};

struct EvidenceSignalCoverage {
    std::uint64_t observed{};
    std::uint64_t not_exposed{};
    std::uint64_t unavailable{};
};

struct EvidenceInspectionSummaryV2 {
    std::uint64_t invalid_container_id_entry_count{};
    std::uint64_t container_limit_omitted_entry_count{};
    // Indexed by ArtifactMemoryMetric. Each container observation contributes one state per row.
    std::array<EvidenceSignalCoverage,
               static_cast<std::size_t>(artifact::ArtifactMemoryMetric::psi_full) + 1U>
        signals{};
};

struct EvidenceInspectionSummary {
    std::filesystem::path artifact_path;
    std::uint32_t schema_version;
    std::string application_version;
    std::uint32_t requested_sample_count;
    std::string requested_interval_ms;
    std::uint32_t completed_sample_count;
    std::string first_capture_at_utc;
    std::string last_capture_at_utc;
    std::uint64_t discovery_warning_count;
    std::uint64_t skipped_container_count;
    bool incomplete;
    std::string terminal_outcome;
    std::vector<EvidenceInspectionContainerSummary> containers;
    std::optional<EvidenceInspectionSummaryV2> schema_v2{};
};

struct EvidenceInspectionError {
    std::string detail;
};

// Treats the artifact as untrusted local input and returns a summary only after contract
// validation.
[[nodiscard]] std::expected<EvidenceInspectionSummary, EvidenceInspectionError>
inspect_evidence_artifact(const std::filesystem::path &path);

} // namespace memoptima

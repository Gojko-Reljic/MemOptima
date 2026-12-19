#pragma once

#include <memoptima/evidence/artifact_manifest.hpp>
#include <memoptima/evidence/container_identity.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace memoptima::evidence {

inline constexpr std::size_t kArtifactCatalogMaximumContainerWindows = 4096U;

// The catalog retains only temporal observation bounds needed to order sessions and reject
// ambiguity. A later analyzer rereads the selected artifacts instead of retaining every sample in
// memory.
struct ArtifactCatalogObservationWindow {
    ContainerIdentity identity;
    std::string minimum_captured_at_utc;
    std::string maximum_captured_at_utc;
};

struct ArtifactCatalogSession {
    std::filesystem::path artifact_path;
    std::string started_at_utc;
    std::uint64_t requested_interval_ms;
    bool incomplete;
    std::vector<ArtifactCatalogObservationWindow> container_windows;
};

struct ArtifactCatalog {
    std::vector<ArtifactCatalogSession> sessions;
};

enum class ArtifactCatalogErrorCode {
    artifact_validation_failed,
    ambiguous_session_overlap,
    resource_limit_exceeded,
};

struct ArtifactCatalogError {
    ArtifactCatalogErrorCode code;
    std::filesystem::path artifact_path;
    std::string detail;
};

// Loads version-1 artifacts through the shared safe validator, sorts them by session start time,
// and rejects overlapping observation windows for the same strict container identity.
[[nodiscard]] std::expected<ArtifactCatalog, ArtifactCatalogError>
load_artifact_catalog(const ArtifactManifest &manifest);

// Accepts version 1 or 2 per artifact, with the same ordering and overlap rules.
[[nodiscard]] std::expected<ArtifactCatalog, ArtifactCatalogError>
load_artifact_catalog_v1_v2(const ArtifactManifest &manifest);

} // namespace memoptima::evidence

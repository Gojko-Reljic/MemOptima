#include <memoptima/evidence/evidence_artifact_stream.hpp>
#include <memoptima/trends/evidence_session_catalog.hpp>

#include "evidence_artifact_path.hpp"
#include "evidence_replay_metadata.hpp"
#include "utc_timestamp_parser.hpp"

#include <algorithm>
#include <cassert>
#include <optional>
#include <string>
#include <utility>

namespace memoptima::trends {
namespace {

[[nodiscard]] std::unexpected<TrendEvidenceCatalogError>
catalog_error(TrendEvidenceCatalogErrorCode code, const std::filesystem::path &artifact_path,
              std::string detail) {
    return std::unexpected(TrendEvidenceCatalogError{
        .code = code,
        .artifact_path = artifact_path,
        .detail = std::move(detail),
    });
}

[[nodiscard]] TrendEvidenceSession
to_trend_session(const std::filesystem::path &artifact_path,
                 evidence::detail::ArtifactReplayMetadata metadata) {
    TrendEvidenceSession session{
        .artifact_path = artifact_path,
        .started_at_utc = std::move(metadata.started_at_utc),
        .requested_interval_ms = metadata.requested_interval_ms,
        .incomplete = metadata.incomplete,
        .container_windows = {},
    };
    session.container_windows.reserve(metadata.container_windows.size());
    for (auto &window : metadata.container_windows) {
        session.container_windows.push_back(
            {.identity = std::move(window.identity),
             .minimum_captured_at_utc = std::move(window.minimum_captured_at_utc),
             .maximum_captured_at_utc = std::move(window.maximum_captured_at_utc)});
    }
    return session;
}

class CatalogSink final : public evidence::ArtifactSink {
  public:
    explicit CatalogSink(const std::filesystem::path &artifact_path)
        : artifact_path_{artifact_path} {}

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &start) override {
        replay_metadata_.emplace(detail::format_canonical_utc_timestamp(start.started_at),
                                 start.requested_interval_ms);
        return {};
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSample &sample) override {
        const std::string captured_at = detail::format_canonical_utc_timestamp(sample.captured_at);
        for (const auto &container : sample.containers) {
            assert(replay_metadata_.has_value());
            const auto observed = replay_metadata_->observe(container.identity, captured_at);
            if (!observed.has_value()) {
                replay_error_ = observed.error();
                return std::unexpected(evidence::ArtifactTraversalError{
                    .detail = "Line " + std::to_string(sample.line_number) +
                              ": the artifact exceeds the configured container-window limit.",
                });
            }
        }
        return {};
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionEnd &) override {
        return {};
    }

    [[nodiscard]] TrendEvidenceSession finish(bool incomplete) && {
        assert(replay_metadata_.has_value());
        return to_trend_session(artifact_path_, std::move(*replay_metadata_).finish(incomplete));
    }

    [[nodiscard]] std::optional<evidence::detail::ReplayMetadataAccumulatorError>
    replay_error() const {
        return replay_error_;
    }

  private:
    std::filesystem::path artifact_path_;
    std::optional<evidence::detail::ReplayMetadataAccumulator> replay_metadata_;
    std::optional<evidence::detail::ReplayMetadataAccumulatorError> replay_error_;
};

[[nodiscard]] std::expected<TrendEvidenceSession, TrendEvidenceCatalogError>
load_session(const std::filesystem::path &manifest_directory,
             const std::filesystem::path &artifact_path) {
    const auto relative_path =
        evidence::detail::relative_artifact_path(manifest_directory, artifact_path);
    if (!relative_path.has_value()) {
        return catalog_error(TrendEvidenceCatalogErrorCode::artifact_validation_failed,
                             artifact_path, "The artifact path is outside the manifest directory.");
    }
    CatalogSink sink{artifact_path};
    const auto traversal =
        evidence::traverse_artifact_beneath(manifest_directory, *relative_path, sink);
    if (!traversal.has_value()) {
        const auto code =
            sink.replay_error() ==
                    evidence::detail::ReplayMetadataAccumulatorError::window_limit_exceeded
                ? TrendEvidenceCatalogErrorCode::resource_limit_exceeded
                : TrendEvidenceCatalogErrorCode::artifact_validation_failed;
        return catalog_error(code, artifact_path, traversal.error().detail);
    }
    return std::move(sink).finish(traversal->incomplete);
}

} // namespace

std::expected<TrendEvidenceCatalog, TrendEvidenceCatalogError>
load_trend_evidence_catalog(const evidence::ArtifactManifest &manifest) {
    if (manifest.artifact_paths.size() > evidence::kArtifactManifestMaximumArtifacts) {
        return catalog_error(TrendEvidenceCatalogErrorCode::resource_limit_exceeded, {},
                             "The manifest exceeds the configured artifact limit.");
    }

    TrendEvidenceCatalog catalog;
    catalog.sessions.reserve(manifest.artifact_paths.size());
    for (const auto &artifact_path : manifest.artifact_paths) {
        auto session = load_session(manifest.directory, artifact_path);
        if (!session.has_value()) {
            return std::unexpected(session.error());
        }
        catalog.sessions.push_back(std::move(*session));
    }

    // A path tie-breaker makes catalog and replay order reproducible when sessions start together.
    std::ranges::sort(catalog.sessions,
                      [](const TrendEvidenceSession &left, const TrendEvidenceSession &right) {
                          if (left.started_at_utc != right.started_at_utc) {
                              return left.started_at_utc < right.started_at_utc;
                          }
                          return left.artifact_path.native() < right.artifact_path.native();
                      });

    // Overlapping windows would make one logical timeline ambiguous, so reject them before replay.
    std::map<TrendContainerIdentity, std::string> observed_through;
    for (const auto &session : catalog.sessions) {
        for (const auto &window : session.container_windows) {
            const auto prior = observed_through.find(window.identity);
            if (prior != observed_through.end() &&
                window.minimum_captured_at_utc <= prior->second) {
                return catalog_error(
                    TrendEvidenceCatalogErrorCode::ambiguous_session_overlap, session.artifact_path,
                    "The artifact overlaps a previously selected session for container '" +
                        window.identity.container_id + "' and cgroup path '" +
                        window.identity.cgroup_path + "'.");
            }
            if (prior == observed_through.end()) {
                observed_through.emplace(window.identity, window.maximum_captured_at_utc);
            } else {
                prior->second = std::max(prior->second, window.maximum_captured_at_utc);
            }
        }
    }
    return catalog;
}

} // namespace memoptima::trends

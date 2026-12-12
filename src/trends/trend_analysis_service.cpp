#include <memoptima/evidence/evidence_artifact_stream.hpp>
#include <memoptima/trends/trend_analysis_service.hpp>

#include "evidence_artifact_path.hpp"
#include "evidence_replay_metadata.hpp"
#include "trend_analysis_replay.hpp"
#include "utc_timestamp_parser.hpp"

#include <cassert>
#include <string>
#include <utility>

namespace memoptima::trends {
namespace {

[[nodiscard]] std::unexpected<TrendAnalysisError>
service_error(TrendAnalysisErrorCode code, std::optional<std::filesystem::path> artifact_path,
              std::string detail) {
    return std::unexpected(TrendAnalysisError{
        .code = code,
        .artifact_path = std::move(artifact_path),
        .detail = std::move(detail),
    });
}

[[nodiscard]] TrendMemoryMaximum to_trend_maximum(const evidence::ArtifactMemoryLimit &maximum) {
    using SourceKind = evidence::ArtifactMemoryLimitKind;
    using TargetKind = TrendMemoryMaximumKind;
    switch (maximum.kind) {
    case SourceKind::finite:
        return {.kind = TargetKind::finite, .bytes = maximum.bytes};
    case SourceKind::unlimited:
        return {.kind = TargetKind::unlimited};
    case SourceKind::unavailable:
        return {.kind = TargetKind::unavailable};
    }
    return {.kind = TargetKind::unavailable};
}

[[nodiscard]] evidence::detail::ArtifactReplayMetadata
to_artifact_replay_metadata(const TrendEvidenceSession &session) {
    evidence::detail::ArtifactReplayMetadata metadata{
        .started_at_utc = session.started_at_utc,
        .requested_interval_ms = session.requested_interval_ms,
        .incomplete = session.incomplete,
        .container_windows = {},
    };
    metadata.container_windows.reserve(session.container_windows.size());
    for (const auto &window : session.container_windows) {
        metadata.container_windows.push_back(
            {.identity = window.identity,
             .minimum_captured_at_utc = window.minimum_captured_at_utc,
             .maximum_captured_at_utc = window.maximum_captured_at_utc});
    }
    return metadata;
}

class ReplaySink final : public evidence::ArtifactSink {
  public:
    explicit ReplaySink(TrendAnalyzer &analyzer) : analyzer_{analyzer} {}

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &start) override {
        replay_metadata_.emplace(
            memoptima::detail::format_canonical_utc_timestamp(start.started_at),
            start.requested_interval_ms);
        return forward(
            analyzer_.begin_session({.started_at = start.started_at,
                                     .requested_interval_ms = start.requested_interval_ms}));
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSample &sample) override {
        const auto begin = forward(analyzer_.begin_sample({.captured_at = sample.captured_at}));
        if (!begin.has_value()) {
            return begin;
        }

        const std::string captured_at =
            memoptima::detail::format_canonical_utc_timestamp(sample.captured_at);
        for (const auto &container : sample.containers) {
            assert(replay_metadata_.has_value());
            const auto window = replay_metadata_->observe(container.identity, captured_at);
            if (!window.has_value()) {
                return std::unexpected(evidence::ArtifactTraversalError{
                    .detail =
                        "The replayed artifact exceeds the configured container-window limit.",
                });
            }
            const auto observed = forward(
                analyzer_.observe({.identity = container.identity,
                                   .current_memory_bytes = container.current_memory_bytes,
                                   .maximum_memory = to_trend_maximum(container.maximum_memory)}));
            if (!observed.has_value()) {
                return observed;
            }
        }
        return forward(analyzer_.end_sample());
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionEnd &) override {
        return {};
    }

    [[nodiscard]] const std::optional<TrendAnalyzerError> &analyzer_error() const {
        return analyzer_error_;
    }

    [[nodiscard]] evidence::detail::ArtifactReplayMetadata finish(bool incomplete) && {
        assert(replay_metadata_.has_value());
        return std::move(*replay_metadata_).finish(incomplete);
    }

  private:
    std::expected<void, evidence::ArtifactTraversalError>
    forward(std::expected<void, TrendAnalyzerError> result) {
        if (result.has_value()) {
            return {};
        }
        analyzer_error_ = result.error();
        return std::unexpected(evidence::ArtifactTraversalError{
            .detail = result.error().detail,
        });
    }

    TrendAnalyzer &analyzer_;
    std::optional<evidence::detail::ReplayMetadataAccumulator> replay_metadata_;
    std::optional<TrendAnalyzerError> analyzer_error_;
};

[[nodiscard]] std::expected<void, TrendAnalysisError>
replay_session(const std::filesystem::path &manifest_directory, const TrendEvidenceSession &session,
               TrendAnalyzer &analyzer) {
    const auto relative_path =
        evidence::detail::relative_artifact_path(manifest_directory, session.artifact_path);
    if (!relative_path.has_value()) {
        return service_error(TrendAnalysisErrorCode::evidence_replay_failed, session.artifact_path,
                             "The artifact path is outside the manifest directory.");
    }
    ReplaySink sink{analyzer};
    const auto traversal =
        evidence::traverse_artifact_beneath(manifest_directory, *relative_path, sink);
    if (sink.analyzer_error().has_value()) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, session.artifact_path,
                             sink.analyzer_error()->detail);
    }
    if (!traversal.has_value()) {
        return service_error(TrendAnalysisErrorCode::evidence_replay_failed, session.artifact_path,
                             traversal.error().detail);
    }

    // Cataloging and replay are separate streaming passes. Reject changed selection metadata
    // between passes; this check intentionally does not compare individual sample values.
    const auto replay_metadata = std::move(sink).finish(traversal->incomplete);
    if (const auto mismatch = evidence::detail::compare_replay_metadata(
            to_artifact_replay_metadata(session), replay_metadata)) {
        return service_error(
            TrendAnalysisErrorCode::evidence_replay_failed, session.artifact_path,
            std::string{evidence::detail::replay_metadata_mismatch_detail(*mismatch)});
    }

    const auto ended = analyzer.end_session({.incomplete = traversal->incomplete});
    if (!ended.has_value()) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, session.artifact_path,
                             ended.error().detail);
    }
    return {};
}

} // namespace

namespace detail {

std::expected<void, TrendAnalysisError>
replay_trend_evidence_session(const std::filesystem::path &manifest_directory,
                              const TrendEvidenceSession &session, TrendAnalyzer &analyzer) {
    return replay_session(manifest_directory, session, analyzer);
}

} // namespace detail

std::expected<TrendAnalysis, TrendAnalysisError>
analyze_trend_manifest(const TrendManifest &manifest) {
    const auto catalog = load_trend_evidence_catalog(manifest);
    if (!catalog.has_value()) {
        return service_error(TrendAnalysisErrorCode::catalog_failed, catalog.error().artifact_path,
                             catalog.error().detail);
    }

    TrendAnalyzer analyzer;
    for (const auto &session : catalog->sessions) {
        const auto replayed =
            detail::replay_trend_evidence_session(manifest.directory, session, analyzer);
        if (!replayed.has_value()) {
            return std::unexpected(replayed.error());
        }
    }

    const auto analysis = analyzer.finish();
    if (!analysis.has_value()) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, std::nullopt,
                             analysis.error().detail);
    }
    return *analysis;
}

} // namespace memoptima::trends

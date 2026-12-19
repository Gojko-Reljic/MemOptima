#include <memoptima/forecast_evaluation/forecast_evaluation_service.hpp>

#include <memoptima/evidence/artifact_catalog.hpp>
#include <memoptima/evidence/evidence_artifact_stream.hpp>

#include "evidence_artifact_path.hpp"
#include "evidence_replay_metadata.hpp"

#include <cassert>
#include <optional>
#include <string>
#include <utility>

#if defined(MEMOPTIMA_TRENDS_PUBLIC_API)
#error "The forecast evaluation layer must not depend on trends."
#endif

namespace memoptima::forecast_evaluation {
namespace {

[[nodiscard]] std::unexpected<ForecastEvaluationError>
service_error(ForecastEvaluationErrorCode code, std::optional<std::filesystem::path> artifact_path,
              std::string detail) {
    return std::unexpected(ForecastEvaluationError{
        .code = code, .artifact_path = std::move(artifact_path), .detail = std::move(detail)});
}

[[nodiscard]] evidence::detail::ArtifactReplayMetadata
to_artifact_replay_metadata(const evidence::ArtifactCatalogSession &session) {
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
    explicit ReplaySink(ForecastEvaluationAnalyzer &analyzer) : analyzer_{analyzer} {}

    bool accepts_schema_v2() const noexcept override { return true; }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &start) override {
        replay_metadata_.emplace(start.started_at_utc, start.requested_interval_ms);
        return forward(
            analyzer_.begin_session({.requested_interval_ms = start.requested_interval_ms}));
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSample &sample) override {
        const auto begin = forward(analyzer_.begin_sample({.captured_at = sample.captured_at}));
        if (!begin.has_value()) {
            return begin;
        }
        for (const auto &container : sample.containers) {
            assert(replay_metadata_.has_value());
            const auto window =
                replay_metadata_->observe(container.identity, sample.captured_at_utc);
            if (!window.has_value()) {
                return std::unexpected(evidence::ArtifactTraversalError{
                    .detail =
                        "The replayed artifact exceeds the configured container-window limit.",
                });
            }
            const auto observed = forward(
                analyzer_.observe({.identity = container.identity,
                                   .current_memory_bytes = container.current_memory_bytes}));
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

    [[nodiscard]] const std::optional<ForecastEvaluationAnalyzerError> &analyzer_error() const {
        return analyzer_error_;
    }

    [[nodiscard]] evidence::detail::ArtifactReplayMetadata finish(bool incomplete) && {
        assert(replay_metadata_.has_value());
        return std::move(*replay_metadata_).finish(incomplete);
    }

  private:
    std::expected<void, evidence::ArtifactTraversalError>
    forward(std::expected<void, ForecastEvaluationAnalyzerError> result) {
        if (result.has_value()) {
            return {};
        }
        analyzer_error_ = result.error();
        return std::unexpected(evidence::ArtifactTraversalError{.detail = result.error().detail});
    }

    ForecastEvaluationAnalyzer &analyzer_;
    std::optional<evidence::detail::ReplayMetadataAccumulator> replay_metadata_;
    std::optional<ForecastEvaluationAnalyzerError> analyzer_error_;
};

std::expected<void, ForecastEvaluationError>
replay_session(const std::filesystem::path &manifest_directory,
               const evidence::ArtifactCatalogSession &session,
               ForecastEvaluationAnalyzer &analyzer) {
    const auto relative_path =
        evidence::detail::relative_artifact_path(manifest_directory, session.artifact_path);
    if (!relative_path.has_value()) {
        return service_error(ForecastEvaluationErrorCode::evidence_replay_failed,
                             session.artifact_path,
                             "The artifact path is outside the manifest directory.");
    }
    ReplaySink sink{analyzer};
    const auto traversal =
        evidence::traverse_artifact_beneath(manifest_directory, *relative_path, sink);
    if (sink.analyzer_error().has_value()) {
        return service_error(ForecastEvaluationErrorCode::analyzer_failed, session.artifact_path,
                             sink.analyzer_error()->detail);
    }
    if (!traversal.has_value()) {
        return service_error(ForecastEvaluationErrorCode::evidence_replay_failed,
                             session.artifact_path, traversal.error().detail);
    }
    const auto metadata = std::move(sink).finish(traversal->incomplete);
    if (const auto mismatch = evidence::detail::compare_replay_metadata(
            to_artifact_replay_metadata(session), metadata)) {
        return service_error(
            ForecastEvaluationErrorCode::evidence_replay_failed, session.artifact_path,
            std::string{evidence::detail::replay_metadata_mismatch_detail(*mismatch)});
    }
    const auto ended = analyzer.end_session({.incomplete = traversal->incomplete});
    if (!ended.has_value()) {
        return service_error(ForecastEvaluationErrorCode::analyzer_failed, session.artifact_path,
                             ended.error().detail);
    }
    return {};
}

} // namespace

std::expected<ForecastEvaluationReport, ForecastEvaluationError>
evaluate_forecast_manifest(const evidence::ArtifactManifest &manifest) {
    const auto catalog = evidence::load_artifact_catalog_v1_v2(manifest);
    if (!catalog.has_value()) {
        return service_error(ForecastEvaluationErrorCode::catalog_failed,
                             catalog.error().artifact_path, catalog.error().detail);
    }

    ForecastEvaluationAnalyzer analyzer;
    for (const auto &session : catalog->sessions) {
        const auto replayed = replay_session(manifest.directory, session, analyzer);
        if (!replayed.has_value()) {
            return std::unexpected(replayed.error());
        }
    }
    const auto report = analyzer.finish();
    if (!report.has_value()) {
        return service_error(ForecastEvaluationErrorCode::analyzer_failed, std::nullopt,
                             report.error().detail);
    }
    return *report;
}

} // namespace memoptima::forecast_evaluation

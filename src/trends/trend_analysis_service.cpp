#include <memoptima/evidence/artifact_catalog.hpp>
#include <memoptima/evidence/evidence_artifact_stream.hpp>
#include <memoptima/trends/trend_analysis_service.hpp>

#include "evidence_artifact_path.hpp"
#include "evidence_replay_metadata.hpp"
#include "trends/trend_signal_storage.hpp"
#include "utc_timestamp_parser.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

#if defined(MEMOPTIMA_FORECAST_EVALUATION_PUBLIC_API)
#error "The trends layer must not depend on forecast evaluation."
#endif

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

// Only the opt-in service owns this state. Slots follow analyzer insertion order.
struct SignalReplay {
    std::vector<TrendSignalSession> sessions;
    std::vector<detail::TrendSignalState> slots;
    std::array<bool, evidence::kArtifactManifestMaximumArtifacts> used{};
    std::size_t manifest_index{};
    detail::TrendSamplePosition position{};

    bool select(const evidence::ArtifactManifest &manifest, const std::filesystem::path &path) {
        for (std::size_t i = 0; i < manifest.artifact_paths.size(); ++i) {
            if (!used.at(i) && manifest.artifact_paths[i].native() == path.native()) {
                used.at(i) = true;
                manifest_index = i;
                return true;
            }
        }
        return false;
    }

    void begin(const evidence::ArtifactSessionStart &start) {
        position = {};
        position.session_index = sessions.size();
        sessions.push_back({manifest_index, start.schema_version, start.started_at,
                            start.requested_interval_ms, false});
    }

    std::expected<void, TrendAnalyzerError> record(const detail::TrendTransition &step,
                                                   const TrendObservation &observation,
                                                   const detail::TrendSignalInput &input) {
        if (!step.receiving_slot && !observation.current_memory_bytes) {
            return {};
        }
        if (!step.receiving_slot || !observation.current_memory_bytes ||
            (step.starts_epoch ? *step.receiving_slot != slots.size()
                               : *step.receiving_slot >= slots.size()) ||
            *step.receiving_slot >= detail::kMaximumEpochResults) {
            return std::unexpected(
                TrendAnalyzerError{TrendAnalyzerErrorCode::invalid_event_sequence,
                                   "Invalid signal epoch association."});
        }
        if (step.starts_epoch) {
            slots.emplace_back();
        }
        slots.at(*step.receiving_slot)
            .add_signals(step, position, *observation.current_memory_bytes, input);
        return {};
    }
};

static_assert(sizeof(SignalReplay) + sizeof(TrendSignalAnalysis) +
                  evidence::kArtifactManifestMaximumArtifacts * sizeof(TrendSignalSession) <=
              detail::kSignalSharedBudget);

class ReplaySink final : public evidence::ArtifactSink {
  public:
    bool accepts_schema_v2() const noexcept override { return true; }

    ReplaySink(TrendAnalyzer &analyzer, SignalReplay *signals)
        : analyzer_{analyzer}, signals_{signals} {}

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &start) override {
        if (signals_) {
            signals_->begin(start);
        }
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

        if (signals_) {
            ++signals_->position.sample_ordinal;
            signals_->position.sample_sequence = sample.sequence;
            signals_->position.captured_at = sample.captured_at;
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
            const auto observed = observe(container);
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
    observe(const evidence::ArtifactContainerObservation &container) {
        const TrendObservation observation{container.identity, container.current_memory_bytes,
                                           to_trend_maximum(container.maximum_memory)};
        if (!signals_) {
            return forward(analyzer_.observe(observation));
        }
        const auto step = detail::TrendReplayAccess::observe(analyzer_, observation);
        if (!step) {
            return forward(std::unexpected(step.error()));
        }
        const auto input =
            detail::project_trend_signals(signals_->sessions.back().schema_version, container);
        if (!input) {
            return std::unexpected(input.error());
        }
        return forward(signals_->record(*step, observation, *input));
    }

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
    SignalReplay *signals_;
    std::optional<evidence::detail::ReplayMetadataAccumulator> replay_metadata_;
    std::optional<TrendAnalyzerError> analyzer_error_;
};

[[nodiscard]] std::expected<void, TrendAnalysisError>
replay_session(const std::filesystem::path &manifest_directory,
               const evidence::ArtifactCatalogSession &session, TrendAnalyzer &analyzer,
               SignalReplay *signals) {
    const auto relative_path =
        evidence::detail::relative_artifact_path(manifest_directory, session.artifact_path);
    if (!relative_path.has_value()) {
        return service_error(TrendAnalysisErrorCode::evidence_replay_failed, session.artifact_path,
                             "The artifact path is outside the manifest directory.");
    }
    ReplaySink sink{analyzer, signals};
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

    if (signals) {
        signals->sessions.back().incomplete = traversal->incomplete;
    }
    const auto ended = analyzer.end_session({.incomplete = traversal->incomplete});
    if (!ended.has_value()) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, session.artifact_path,
                             ended.error().detail);
    }
    return {};
}

std::expected<void, TrendAnalysisError> replay_manifest(const evidence::ArtifactManifest &manifest,
                                                        TrendAnalyzer &analyzer,
                                                        SignalReplay *signals) {
    const auto catalog = evidence::load_artifact_catalog_v1_v2(manifest);
    if (!catalog.has_value()) {
        return service_error(TrendAnalysisErrorCode::catalog_failed, catalog.error().artifact_path,
                             catalog.error().detail);
    }

    if (signals) {
        // Reserve once to avoid a second allocation of accumulated slots during growth.
        signals->sessions.reserve(catalog->sessions.size());
        signals->slots.reserve(detail::kMaximumEpochResults);
        if (signals->sessions.capacity() > evidence::kArtifactManifestMaximumArtifacts ||
            signals->slots.capacity() > detail::kMaximumEpochResults) {
            return service_error(TrendAnalysisErrorCode::analyzer_failed, std::nullopt,
                                 "Signal storage exceeds the configured capacity.");
        }
    }
    for (const auto &session : catalog->sessions) {
        if (signals && !signals->select(manifest, session.artifact_path)) {
            return service_error(TrendAnalysisErrorCode::analyzer_failed, session.artifact_path,
                                 "The catalog session has no matching manifest entry.");
        }
        const auto replayed = replay_session(manifest.directory, session, analyzer, signals);
        if (!replayed.has_value()) {
            return std::unexpected(replayed.error());
        }
    }

    return {};
}

} // namespace

std::expected<TrendAnalysis, TrendAnalysisError>
analyze_trend_manifest(const evidence::ArtifactManifest &manifest) {
    TrendAnalyzer analyzer;
    if (auto replay = replay_manifest(manifest, analyzer, nullptr); !replay) {
        return std::unexpected(std::move(replay.error()));
    }
    auto analysis = analyzer.finish();
    if (!analysis.has_value()) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, std::nullopt,
                             analysis.error().detail);
    }
    return std::move(*analysis);
}

std::expected<TrendSignalAnalysis, TrendAnalysisError>
analyze_trend_signal_manifest(const evidence::ArtifactManifest &manifest) {
    TrendAnalyzer analyzer;
    SignalReplay signals;
    if (auto replay = replay_manifest(manifest, analyzer, &signals); !replay) {
        return std::unexpected(std::move(replay.error()));
    }
    if (signals.slots.size() != detail::TrendReplayAccess::slot_count(analyzer)) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, std::nullopt,
                             "Signal and analyzer epoch counts differ.");
    }
    TrendSignalAnalysis result{};
    result.sessions = std::move(signals.sessions);
    result.epochs.reserve(signals.slots.size());
    const auto spare = result.epochs.capacity() - signals.slots.size();
    const auto remaining = detail::kSignalPayloadBudget - detail::kSignalSharedBudget -
                           signals.slots.capacity() * sizeof(detail::TrendSignalState) -
                           signals.slots.size() * detail::kSignalResultBytes;
    if (spare > remaining / sizeof(TrendSignalEpoch)) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, std::nullopt,
                             "Signal result storage exceeds the configured capacity.");
    }
    const auto summary =
        detail::TrendReplayAccess::finish_in_order(analyzer, [&](TrendEpochResult &&epoch) {
            const auto &slot = signals.slots.at(result.epochs.size());
            result.epochs.push_back({std::move(epoch), slot.endpoint.session_index,
                                     slot.endpoint.sample_sequence, slot.anonymous.finish(),
                                     slot.file_backed.finish(), slot.shmem.finish(),
                                     slot.swap.finish(), slot.psi_some.finish_pressure(),
                                     slot.psi_full.finish_pressure(), slot.refault_anon.finish(),
                                     slot.refault_file.finish(), slot.major_faults.finish()});
        });
    if (!summary) {
        return service_error(TrendAnalysisErrorCode::analyzer_failed, std::nullopt,
                             summary.error().detail);
    }
    result.summary = *summary;
    std::ranges::sort(result.epochs, {}, [](const TrendSignalEpoch &row) {
        return std::tie(row.epoch.identity, row.epoch.epoch_index);
    });
    return result;
}

} // namespace memoptima::trends

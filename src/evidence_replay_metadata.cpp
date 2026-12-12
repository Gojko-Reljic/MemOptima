#include "evidence_replay_metadata.hpp"

#include <utility>

namespace memoptima::evidence::detail {

ReplayMetadataAccumulator::ReplayMetadataAccumulator(std::string started_at_utc,
                                                     const std::uint64_t requested_interval_ms)
    : metadata_{.started_at_utc = std::move(started_at_utc),
                .requested_interval_ms = requested_interval_ms,
                .incomplete = false,
                .container_windows = {}} {}

std::expected<void, ReplayMetadataAccumulatorError>
ReplayMetadataAccumulator::observe(const ContainerIdentity &identity,
                                   const std::string_view captured_at_utc) {
    if (!windows_.contains(identity) && windows_.size() >= kMaximumArtifactReplayWindows) {
        return std::unexpected(ReplayMetadataAccumulatorError::window_limit_exceeded);
    }
    auto [position, inserted] = windows_.try_emplace(
        identity,
        ArtifactObservationWindow{.identity = identity,
                                  .minimum_captured_at_utc = std::string{captured_at_utc},
                                  .maximum_captured_at_utc = std::string{captured_at_utc}});
    if (!inserted) {
        if (captured_at_utc < position->second.minimum_captured_at_utc) {
            position->second.minimum_captured_at_utc = captured_at_utc;
        }
        if (captured_at_utc > position->second.maximum_captured_at_utc) {
            position->second.maximum_captured_at_utc = captured_at_utc;
        }
    }
    return {};
}

ArtifactReplayMetadata ReplayMetadataAccumulator::finish(const bool incomplete) && {
    metadata_.incomplete = incomplete;
    for (auto &[identity, window] : windows_) {
        (void)identity;
        metadata_.container_windows.push_back(std::move(window));
    }
    return std::move(metadata_);
}

std::optional<ReplayMetadataMismatch>
compare_replay_metadata(const ArtifactReplayMetadata &catalog,
                        const ArtifactReplayMetadata &replay) {
    if (catalog.started_at_utc != replay.started_at_utc) {
        return ReplayMetadataMismatch::session_start_timestamp;
    }
    if (catalog.requested_interval_ms != replay.requested_interval_ms) {
        return ReplayMetadataMismatch::requested_interval;
    }
    if (catalog.incomplete != replay.incomplete) {
        return ReplayMetadataMismatch::completion_state;
    }

    std::map<ContainerIdentity, ArtifactObservationWindow> catalog_windows;
    for (const auto &window : catalog.container_windows) {
        catalog_windows.emplace(window.identity, window);
    }
    std::map<ContainerIdentity, ArtifactObservationWindow> replay_windows;
    for (const auto &window : replay.container_windows) {
        replay_windows.emplace(window.identity, window);
    }
    if (catalog_windows.size() != replay_windows.size()) {
        return ReplayMetadataMismatch::container_identity_set;
    }
    for (const auto &[identity, catalog_window] : catalog_windows) {
        const auto replay_window = replay_windows.find(identity);
        if (replay_window == replay_windows.end()) {
            return ReplayMetadataMismatch::container_identity_set;
        }
        if (catalog_window.minimum_captured_at_utc !=
                replay_window->second.minimum_captured_at_utc ||
            catalog_window.maximum_captured_at_utc !=
                replay_window->second.maximum_captured_at_utc) {
            return ReplayMetadataMismatch::container_observation_window;
        }
    }
    return std::nullopt;
}

std::string_view replay_metadata_mismatch_detail(const ReplayMetadataMismatch mismatch) {
    switch (mismatch) {
    case ReplayMetadataMismatch::session_start_timestamp:
        return "The replayed session start timestamp differs from the catalog.";
    case ReplayMetadataMismatch::requested_interval:
        return "The replayed requested interval differs from the catalog.";
    case ReplayMetadataMismatch::completion_state:
        return "The replayed completion state differs from the catalog.";
    case ReplayMetadataMismatch::container_identity_set:
        return "The replayed container identity set differs from the catalog.";
    case ReplayMetadataMismatch::container_observation_window:
        return "The replayed container observation window differs from the catalog.";
    }
    return "The replayed metadata differs from the catalog.";
}

} // namespace memoptima::evidence::detail

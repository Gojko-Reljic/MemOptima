#pragma once

#include <memoptima/evidence/container_identity.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace memoptima::evidence::detail {

inline constexpr std::size_t kMaximumArtifactReplayWindows = 4096U;

struct ArtifactObservationWindow {
    ContainerIdentity identity;
    std::string minimum_captured_at_utc;
    std::string maximum_captured_at_utc;
};

struct ArtifactReplayMetadata {
    std::string started_at_utc;
    std::uint64_t requested_interval_ms{};
    bool incomplete{};
    std::vector<ArtifactObservationWindow> container_windows;
};

enum class ReplayMetadataAccumulatorError {
    window_limit_exceeded,
};

class ReplayMetadataAccumulator {
  public:
    ReplayMetadataAccumulator(std::string started_at_utc, std::uint64_t requested_interval_ms);

    [[nodiscard]] std::expected<void, ReplayMetadataAccumulatorError>
    observe(const ContainerIdentity &identity, std::string_view captured_at_utc);

    [[nodiscard]] ArtifactReplayMetadata finish(bool incomplete) &&;

  private:
    ArtifactReplayMetadata metadata_;
    std::map<ContainerIdentity, ArtifactObservationWindow> windows_;
};

enum class ReplayMetadataMismatch {
    session_start_timestamp,
    requested_interval,
    completion_state,
    container_identity_set,
    container_observation_window,
};

// Returns the first mismatch in the stable order used by both replay consumers.
[[nodiscard]] std::optional<ReplayMetadataMismatch>
compare_replay_metadata(const ArtifactReplayMetadata &catalog,
                        const ArtifactReplayMetadata &replay);

[[nodiscard]] std::string_view replay_metadata_mismatch_detail(ReplayMetadataMismatch mismatch);

} // namespace memoptima::evidence::detail

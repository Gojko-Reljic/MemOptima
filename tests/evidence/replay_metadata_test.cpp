#include "evidence_replay_metadata.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <utility>

namespace memoptima::evidence::detail {
namespace {

[[nodiscard]] ContainerIdentity identity(std::string container_id = "a",
                                         std::string cgroup_path = "/docker/a") {
    return {.container_id = std::move(container_id), .cgroup_path = std::move(cgroup_path)};
}

[[nodiscard]] ArtifactReplayMetadata metadata() {
    return {.started_at_utc = "2026-12-12T12:00:00.000Z",
            .requested_interval_ms = 10'000U,
            .incomplete = false,
            .container_windows = {{.identity = identity(),
                                   .minimum_captured_at_utc = "2026-12-12T12:00:00.000Z",
                                   .maximum_captured_at_utc = "2026-12-12T12:00:20.000Z"}}};
}

TEST(ReplayMetadataAccumulator, RetainsTheFullObservationWindow) {
    ReplayMetadataAccumulator accumulator{"2026-12-12T12:00:00.000Z", 10'000U};
    ASSERT_TRUE(accumulator.observe(identity(), "2026-12-12T12:00:20.000Z").has_value());
    ASSERT_TRUE(accumulator.observe(identity(), "2026-12-12T12:00:00.000Z").has_value());

    const auto result = std::move(accumulator).finish(true);

    EXPECT_EQ(result.started_at_utc, "2026-12-12T12:00:00.000Z");
    EXPECT_EQ(result.requested_interval_ms, 10'000U);
    EXPECT_TRUE(result.incomplete);
    ASSERT_EQ(result.container_windows.size(), 1U);
    EXPECT_EQ(result.container_windows.front().minimum_captured_at_utc, "2026-12-12T12:00:00.000Z");
    EXPECT_EQ(result.container_windows.front().maximum_captured_at_utc, "2026-12-12T12:00:20.000Z");
}

TEST(ReplayMetadataAccumulator, RejectsTheFirstWindowBeyondTheLimitBeforeInsertion) {
    ReplayMetadataAccumulator accumulator{"2026-12-12T12:00:00.000Z", 10'000U};
    for (std::size_t index{}; index < kMaximumArtifactReplayWindows; ++index) {
        EXPECT_TRUE(
            accumulator
                .observe(identity(std::to_string(index), "/docker/" + std::to_string(index)),
                         "2026-12-12T12:00:00.000Z")
                .has_value());
    }

    const auto exceeded =
        accumulator.observe(identity("overflow", "/docker/overflow"), "2026-12-12T12:00:00.000Z");

    ASSERT_FALSE(exceeded.has_value());
    EXPECT_EQ(exceeded.error(), ReplayMetadataAccumulatorError::window_limit_exceeded);
}

TEST(ReplayMetadata, ReportsStableMismatchKindsAndDetails) {
    const auto catalog = metadata();
    auto start_time = catalog;
    start_time.started_at_utc = "2026-12-12T12:00:01.000Z";
    auto interval = catalog;
    interval.requested_interval_ms = 20'000U;
    auto completion = catalog;
    completion.incomplete = true;
    auto identity_set = catalog;
    identity_set.container_windows.front().identity.cgroup_path = "/different";
    auto window = catalog;
    window.container_windows.front().minimum_captured_at_utc = "2026-12-12T11:59:59.000Z";

    struct MismatchCase {
        ArtifactReplayMetadata replay;
        ReplayMetadataMismatch expected;
        std::string_view detail;
    };
    const std::array cases{
        MismatchCase{std::move(start_time), ReplayMetadataMismatch::session_start_timestamp,
                     "The replayed session start timestamp differs from the catalog."},
        MismatchCase{std::move(interval), ReplayMetadataMismatch::requested_interval,
                     "The replayed requested interval differs from the catalog."},
        MismatchCase{std::move(completion), ReplayMetadataMismatch::completion_state,
                     "The replayed completion state differs from the catalog."},
        MismatchCase{std::move(identity_set), ReplayMetadataMismatch::container_identity_set,
                     "The replayed container identity set differs from the catalog."},
        MismatchCase{std::move(window), ReplayMetadataMismatch::container_observation_window,
                     "The replayed container observation window differs from the catalog."}};

    EXPECT_FALSE(compare_replay_metadata(catalog, catalog).has_value());
    for (const auto &test_case : cases) {
        const auto mismatch = compare_replay_metadata(catalog, test_case.replay);
        ASSERT_TRUE(mismatch.has_value());
        EXPECT_EQ(*mismatch, test_case.expected);
        EXPECT_EQ(replay_metadata_mismatch_detail(*mismatch), test_case.detail);
    }
}

} // namespace
} // namespace memoptima::evidence::detail

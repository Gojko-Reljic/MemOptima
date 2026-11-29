#include <memoptima/container_observation_summary.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace memoptima {
namespace {

[[nodiscard]] CgroupMetricReadError unavailable(std::string source_name) {
    return {.code = CgroupMetricReadErrorCode::file_open_failed,
            .source_name = std::move(source_name),
            .detail = "Unable to open the metric."};
}

[[nodiscard]] DockerContainerMemorySnapshot make_container() {
    constexpr std::string_view kId{
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"};
    const auto id = DockerContainerId::parse(kId);
    EXPECT_TRUE(id.has_value());
    return {
        .container_id = *id,
        .cgroup_path = "/sys/fs/cgroup/docker/test",
        .memory =
            {
                .current_memory = CgroupByteMetric{90U},
                .limits = {.high = CgroupMemoryLimitMetric{100U},
                           .maximum = CgroupMemoryLimitMetric{120U}},
                .events = {.high = CgroupEventMetric{1U},
                           .maximum = CgroupEventMetric{2U},
                           .oom = CgroupEventMetric{3U},
                           .oom_kill = CgroupEventMetric{4U}},
                .composition = {.anonymous = CgroupByteMetric{5U},
                                .file_backed = CgroupByteMetric{6U}},
                .current_swap = CgroupByteMetric{7U},
                .pressure = {.some = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}},
                             .full = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}}},
            },
    };
}

TEST(ContainerObservationSummary, ClassifiesCompleteFiniteBoundaryObservations) {
    const ContainerObservationSummary summary =
        summarize_docker_container_observation(make_container());

    EXPECT_EQ(summary.evidence_status, ContainerObservationEvidenceStatus::complete);
    EXPECT_EQ(summary.above_high, ContainerBoundaryState::not_above);
    EXPECT_TRUE(summary.unavailable_core_metrics.empty());
    EXPECT_TRUE(summary.unavailable_context_metrics.empty());
}

TEST(ContainerObservationSummary, MarksAReachedHighBoundary) {
    DockerContainerMemorySnapshot container = make_container();
    container.memory.current_memory = CgroupByteMetric{100U};

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);

    EXPECT_EQ(summary.above_high, ContainerBoundaryState::above);
}

TEST(ContainerObservationSummary, RepresentsAnUnlimitedHighBoundaryExplicitly) {
    DockerContainerMemorySnapshot container = make_container();
    container.memory.limits.high = CgroupMemoryLimitMetric{std::nullopt};

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);

    EXPECT_EQ(summary.evidence_status, ContainerObservationEvidenceStatus::complete);
    EXPECT_EQ(summary.above_high, ContainerBoundaryState::no_boundary);
}

TEST(ContainerObservationSummary, SeparatesMissingCoreAndContextEvidence) {
    DockerContainerMemorySnapshot container = make_container();
    container.memory.current_memory = std::unexpected(unavailable("memory.current"));
    container.memory.pressure.some = std::unexpected(unavailable("memory.pressure"));

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);

    EXPECT_EQ(summary.evidence_status, ContainerObservationEvidenceStatus::partial);
    EXPECT_EQ(summary.above_high, ContainerBoundaryState::unknown);
    ASSERT_EQ(summary.unavailable_core_metrics.size(), 1U);
    EXPECT_EQ(summary.unavailable_core_metrics.front().source_name, "memory.current");
    ASSERT_EQ(summary.unavailable_context_metrics.size(), 1U);
    EXPECT_EQ(summary.unavailable_context_metrics.front().source_name, "memory.pressure");
}

TEST(ContainerObservationSummary, DoesNotLetUnavailableContextChangeCompleteEvidence) {
    DockerContainerMemorySnapshot container = make_container();
    container.memory.pressure.some = std::unexpected(unavailable("memory.pressure"));

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);

    EXPECT_EQ(summary.evidence_status, ContainerObservationEvidenceStatus::complete);
    ASSERT_EQ(summary.unavailable_context_metrics.size(), 1U);
    EXPECT_EQ(summary.unavailable_context_metrics.front().source_name, "memory.pressure");
}

TEST(ContainerObservationSummary, RequiresCurrentAndBothOomCountersForAnyClaim) {
    DockerContainerMemorySnapshot container = make_container();
    container.memory.current_memory = std::unexpected(unavailable("memory.current"));
    container.memory.events.oom = std::unexpected(unavailable("memory.events"));
    container.memory.events.oom_kill = std::unexpected(unavailable("memory.events"));

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);

    EXPECT_EQ(summary.evidence_status, ContainerObservationEvidenceStatus::insufficient);
    EXPECT_EQ(summary.above_high, ContainerBoundaryState::unknown);
}

TEST(ContainerObservationSummary, RetainsOomKillValuesWithoutAnAssessmentClassification) {
    DockerContainerMemorySnapshot container = make_container();
    container.memory.events.oom_kill = CgroupEventMetric{42U};

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);

    ASSERT_TRUE(summary.memory.events.oom_kill.has_value());
    EXPECT_EQ(*summary.memory.events.oom_kill, 42U);
}

} // namespace
} // namespace memoptima

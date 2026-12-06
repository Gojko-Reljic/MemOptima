#include "cli/container_observations_formatter.hpp"
#include "cli/formatting.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace memoptima::cli {
namespace {

constexpr std::string_view kScanObservationWindow{
    "Observed at:  2026-11-29T10:15:02Z (during a scan of all supported containers)"};
constexpr std::uint64_t kMebibyte = std::uint64_t{1024} * 1024U;

[[nodiscard]] CgroupMetricReadError unavailable(std::string source_name) {
    return {.code = CgroupMetricReadErrorCode::file_open_failed,
            .source_name = std::move(source_name),
            .detail = "Unable to open the metric."};
}

[[nodiscard]] DockerContainerMemorySnapshot
make_container(const std::string &id, std::uint64_t current, std::optional<std::uint64_t> high,
               std::optional<std::uint64_t> maximum, std::uint64_t oom, std::uint64_t oom_kill) {
    const auto parsed_id = DockerContainerId::parse(id);
    EXPECT_TRUE(parsed_id.has_value());
    return {
        .container_id = *parsed_id,
        .cgroup_path = "/sys/fs/cgroup/docker/" + id,
        .memory =
            {
                .current_memory = CgroupByteMetric{current},
                .limits = {.high = CgroupMemoryLimitMetric{high},
                           .maximum = CgroupMemoryLimitMetric{maximum}},
                .events = {.high = CgroupEventMetric{0U},
                           .maximum = CgroupEventMetric{0U},
                           .oom = CgroupEventMetric{oom},
                           .oom_kill = CgroupEventMetric{oom_kill}},
                .composition = {.anonymous = CgroupByteMetric{0U},
                                .file_backed = CgroupByteMetric{0U}},
                .current_swap = CgroupByteMetric{0U},
                .pressure = {.some = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}},
                             .full = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}}},
            },
    };
}

[[nodiscard]] ContainerObservationScanResult
make_result(std::vector<DockerContainerMemorySnapshot> containers) {
    DockerContainerScanResult scan_result{
        .containers = std::move(containers), .skipped_container_count = 0U, .warnings = {}};
    return summarize_docker_container_observations(scan_result);
}

TEST(ContainerObservationsFormatter, FormatsNeutralSummaryWithContextNotes) {
    const std::string first_id{"aaaaaaaaaaaa0aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    const std::string second_id{"aaaaaaaaaaaa1aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    const ContainerObservationScanResult result = make_result(
        {make_container(second_id, kMebibyte, 2U * kMebibyte, 4U * kMebibyte, 3U, 2U),
         make_container(first_id, 2U * kMebibyte, 2U * kMebibyte, 4U * kMebibyte, 0U, 1U)});

    const std::string output =
        format_container_observation_scan_result(result, kScanObservationWindow);

    EXPECT_NE(output.find("Docker container observations"), std::string::npos);
    EXPECT_NE(output.find(kScanObservationWindow), std::string::npos);
    EXPECT_NE(output.find("CONTAINER"), std::string::npos);
    EXPECT_NE(output.find("MEMORY.MAX"), std::string::npos);
    EXPECT_NE(output.find("OOM KILLS*"), std::string::npos);
    EXPECT_NE(output.find("OOM EVENTS*"), std::string::npos);
    EXPECT_NE(output.find("complete"), std::string::npos);
    EXPECT_NE(output.find("50.0%"), std::string::npos);
    EXPECT_NE(output.find("yes"), std::string::npos);
    EXPECT_NE(output.find(std::string{kCumulativeEventCounterNote}), std::string::npos);
    EXPECT_NE(output.find(std::string{kNonAtomicReadNote}), std::string::npos);
    EXPECT_LT(output.find(first_id.substr(0U, 13U)), output.find(second_id.substr(0U, 13U)));
}

TEST(ContainerObservationsFormatter, RepresentsUnlimitedLimitsAndNoBoundaryWithoutAStatusChange) {
    const std::string id(64U, 'b');
    const ContainerObservationScanResult result =
        make_result({make_container(id, 1024U, std::nullopt, std::nullopt, 0U, 0U)});

    const std::string output =
        format_container_observation_scan_result(result, kScanObservationWindow);

    EXPECT_NE(output.find("max"), std::string::npos);
    EXPECT_NE(output.find("N/A"), std::string::npos);
    EXPECT_NE(output.find("complete"), std::string::npos);
}

TEST(ContainerObservationsFormatter, DoesNotDivideByAZeroMaximum) {
    const std::string id(64U, 'd');
    const ContainerObservationScanResult result =
        make_result({make_container(id, 0U, 0U, 0U, 0U, 0U)});

    const std::string output =
        format_container_observation_scan_result(result, kScanObservationWindow);

    EXPECT_NE(output.find("N/A"), std::string::npos);
    EXPECT_EQ(output.find("nan"), std::string::npos);
    EXPECT_EQ(output.find("inf"), std::string::npos);
}

TEST(ContainerObservationsFormatter, DisplaysPartialAndInsufficientEvidenceExplicitly) {
    DockerContainerMemorySnapshot partial =
        make_container(std::string(64U, 'e'), 0U, std::nullopt, std::nullopt, 0U, 0U);
    partial.memory.limits.maximum = std::unexpected(unavailable("memory.max"));

    DockerContainerMemorySnapshot insufficient =
        make_container(std::string(64U, 'f'), 0U, std::nullopt, std::nullopt, 0U, 0U);
    insufficient.memory.current_memory = std::unexpected(unavailable("memory.current"));
    insufficient.memory.events.oom = std::unexpected(unavailable("memory.events"));
    insufficient.memory.events.oom_kill = std::unexpected(unavailable("memory.events"));

    const std::string output = format_container_observation_scan_result(
        make_result({std::move(partial), std::move(insufficient)}), kScanObservationWindow);

    EXPECT_NE(output.find("partial"), std::string::npos);
    EXPECT_NE(output.find("insufficient"), std::string::npos);
}

TEST(ContainerObservationsFormatter, UsesTheEstablishedEmptyMessageWithoutNotes) {
    const ContainerObservationScanResult result{
        .containers = {}, .skipped_container_count = 0U, .warnings = {}};

    EXPECT_EQ(format_container_observation_scan_result(result, kScanObservationWindow),
              "No supported rootful Docker containers found.\n");
}

TEST(ContainerObservationsFormatter, DoesNotIntroduceAssessmentLanguage) {
    const std::string id(64U, 'c');
    const std::string output = format_container_observation_scan_result(
        make_result({make_container(id, 0U, std::nullopt, std::nullopt, 0U, 0U)}),
        kScanObservationWindow);

    for (const std::string_view forbidden :
         {"risk", "critical", "moderate", "severity", "healthy", "safe", "leak", "predict"}) {
        EXPECT_EQ(output.find(forbidden), std::string::npos);
    }
}

TEST(ContainerObservationsFormatter, FormatsTheNeutralDetailedObservationReport) {
    const std::string id(64U, '9');
    const ContainerObservationSummary summary = summarize_docker_container_observation(
        make_container(id, 3U * kMebibyte, 2U * kMebibyte, 4U * kMebibyte, 3U, 2U));

    const std::string output = format_container_observation_detail(summary, kScanObservationWindow);

    EXPECT_NE(output.find("Container\n"), std::string::npos);
    EXPECT_NE(output.find(id), std::string::npos);
    EXPECT_NE(output.find(kScanObservationWindow), std::string::npos);
    const std::size_t current_boundary = output.find("Current boundary observations");
    const std::size_t event_history = output.find("Cumulative event history");
    const std::size_t context = output.find("Context");
    const std::size_t availability = output.find("Evidence availability");
    ASSERT_NE(current_boundary, std::string::npos);
    ASSERT_NE(event_history, std::string::npos);
    ASSERT_NE(context, std::string::npos);
    ASSERT_NE(availability, std::string::npos);
    EXPECT_LT(current_boundary, event_history);
    EXPECT_LT(event_history, context);
    EXPECT_LT(context, availability);
    EXPECT_NE(output.find("Above memory.high:   yes"), std::string::npos);
    EXPECT_NE(output.find("oom_kill:"), std::string::npos);
    EXPECT_NE(output.find("Counts processes in this cgroup tree killed by any OOM killer"),
              std::string::npos);
    EXPECT_NE(output.find("Counts memory-limit reclaim attempts that could not satisfy an "
                          "allocation."),
              std::string::npos);
    EXPECT_NE(output.find("Counts occasions when usage reaches memory.max and triggers reclaim"),
              std::string::npos);
    EXPECT_NE(output.find("Counts throttling or direct reclaim above memory.high."),
              std::string::npos);
    EXPECT_NE(
        output.find("File-backed memory includes filesystem cache, tmpfs, and shared memory."),
        std::string::npos);
    EXPECT_NE(output.find("Status:              complete"), std::string::npos);
    EXPECT_NE(output.find("This report describes observed values and cumulative counters."),
              std::string::npos);

    for (const std::string_view forbidden :
         {"risk", "critical", "moderate", "severity", "healthy", "safe"}) {
        EXPECT_EQ(output.find(forbidden), std::string::npos);
    }
}

TEST(ContainerObservationsFormatter, UsesCounterDefinitionsIndependentOfCounterValues) {
    const std::string zero_id(64U, '1');
    const std::string nonzero_id(64U, '2');
    const std::string zero_output =
        format_container_observation_detail(summarize_docker_container_observation(make_container(
                                                zero_id, 0U, std::nullopt, std::nullopt, 0U, 0U)),
                                            kScanObservationWindow);
    const std::string nonzero_output = format_container_observation_detail(
        summarize_docker_container_observation(
            make_container(nonzero_id, 1U, std::nullopt, std::nullopt, 3U, 2U)),
        kScanObservationWindow);

    for (const std::string_view description :
         {"Counts processes in this cgroup tree killed by any OOM killer, including host-wide OOM.",
          "Counts memory-limit reclaim attempts that could not satisfy an allocation.",
          "Counts occasions when usage reaches memory.max and triggers reclaim; this can be normal "
          "at the limit.",
          "Counts throttling or direct reclaim above memory.high."}) {
        EXPECT_NE(zero_output.find(description), std::string::npos);
        EXPECT_NE(nonzero_output.find(description), std::string::npos);
    }

    for (const std::string_view forbidden : {"were killed", "failed"}) {
        EXPECT_EQ(zero_output.find(forbidden), std::string::npos);
        EXPECT_EQ(nonzero_output.find(forbidden), std::string::npos);
    }
}

TEST(ContainerObservationsFormatter, EscapesUnavailableMetricDiagnosticsInTheDetailedReport) {
    DockerContainerMemorySnapshot container =
        make_container(std::string(64U, '7'), 0U, std::nullopt, std::nullopt, 0U, 0U);
    container.memory.current_memory =
        std::unexpected(CgroupMetricReadError{.code = CgroupMetricReadErrorCode::file_open_failed,
                                              .source_name = "memory.current\x1B[31m",
                                              .detail = "Unable to read metric\x1B[0m."});
    container.memory.pressure.some =
        std::unexpected(CgroupMetricReadError{.code = CgroupMetricReadErrorCode::file_open_failed,
                                              .source_name = "memory.pressure",
                                              .detail = "Unavailable\x1B[0m."});

    const ContainerObservationSummary summary = summarize_docker_container_observation(container);
    const std::string output = format_container_observation_detail(summary, kScanObservationWindow);

    EXPECT_NE(output.find("Unavailable core metrics:"), std::string::npos);
    EXPECT_NE(output.find("memory.current\\x1B[31m: Unable to read metric\\x1B[0m."),
              std::string::npos);
    EXPECT_NE(output.find("Unavailable context metrics:"), std::string::npos);
    EXPECT_NE(output.find("memory.pressure: Unavailable\\x1B[0m."), std::string::npos);
    EXPECT_EQ(output.find('\x1B'), std::string::npos);
}

} // namespace
} // namespace memoptima::cli

#include "cli/containers_formatter.hpp"
#include "cli/formatting.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace memoptima::cli {
namespace {

[[nodiscard]] DockerContainerMemorySnapshot
make_container(const std::string &id, std::uint64_t current, std::optional<std::uint64_t> high,
               std::optional<std::uint64_t> maximum, std::uint64_t oom_kills,
               double psi_some_average_10) {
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
                .events = {.high = CgroupEventMetric{0},
                           .maximum = CgroupEventMetric{0},
                           .oom = CgroupEventMetric{0},
                           .oom_kill = CgroupEventMetric{oom_kills}},
                .composition = {.anonymous = CgroupByteMetric{0},
                                .file_backed = CgroupByteMetric{0}},
                .current_swap = CgroupByteMetric{0},
                .pressure = {.some = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{
                                 .average_10_seconds = psi_some_average_10,
                                 .average_60_seconds = 0,
                                 .average_300_seconds = 0,
                                 .total_microseconds = 0}},
                             .full = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{
                                 .average_10_seconds = 0,
                                 .average_60_seconds = 0,
                                 .average_300_seconds = 0,
                                 .total_microseconds = 0}}},
            },
    };
}

TEST(ContainersFormatter, FormatsTheContainerMemoryTable) {
    const std::string id(64, 'a');
    const DockerContainerScanResult result{
        .containers = {make_container(id, 1024ULL * 1024ULL, std::nullopt, 2ULL * 1024ULL * 1024ULL,
                                      3, 2.375)},
        .skipped_container_count = 0,
        .warnings = {},
    };

    const std::string expected =
        "Docker container memory\n\n"
        "CONTAINER ID" +
        std::string(54U, ' ') + "CURRENT" + std::string(7U, ' ') + "MEMORY.HIGH" +
        std::string(3U, ' ') + "MEMORY.MAX" + std::string(4U, ' ') + "OOM KILLS*" +
        std::string(2U, ' ') + "PSI SOME AVG10**\n" + id + std::string(2U, ' ') + "1.00 MiB" +
        std::string(6U, ' ') + "max" + std::string(11U, ' ') + "2.00 MiB" + std::string(6U, ' ') +
        "3" + std::string(11U, ' ') + "2.38%\n\n* " + std::string{kCumulativeEventCounterNote} +
        "\n** " + std::string{kPsiAverageNote} + '\n';

    EXPECT_EQ(format_docker_container_scan_result(result), expected);
}

TEST(ContainersFormatter, FormatsNoContainerMessage) {
    const DockerContainerScanResult result{
        .containers = {}, .skipped_container_count = 0, .warnings = {}};

    EXPECT_EQ(format_docker_container_scan_result(result),
              "No supported rootful Docker containers found.\n");
}

TEST(ContainersFormatter, FormatsWarningsForStandardError) {
    const DockerContainerScanResult result{
        .containers = {},
        .skipped_container_count = 0,
        .warnings = {{.code = DockerContainerScanWarningCode::docker_cgroup_layout_not_found,
                      .cgroup_path = "/sys/fs/cgroup",
                      .detail = "No standard rootful Docker cgroup v2 layout was found."}},
    };

    const std::string output = format_docker_container_scan_warnings(result);

    EXPECT_NE(output.find("Warning:"), std::string::npos);
    EXPECT_NE(output.find("No standard rootful Docker cgroup v2 layout was found."),
              std::string::npos);
    EXPECT_NE(output.find("/sys/fs/cgroup"), std::string::npos);
}

TEST(ContainersFormatter, DisclosesEntriesNotRetainedByTheScan) {
    const DockerContainerScanResult result{
        .containers = {}, .skipped_container_count = 2, .warnings = {}};

    EXPECT_EQ(format_docker_container_scan_warnings(result),
              "Warning: At least 2 Docker cgroup entries were not retained; displayed results may "
              "be incomplete.\n");
}

TEST(ContainersFormatter, FormatsACompleteContainerDetailReport) {
    const std::string id(64, 'b');
    const DockerContainerMemorySnapshot container =
        make_container(id, 1024ULL * 1024ULL, std::nullopt, 2ULL * 1024ULL * 1024ULL, 3, 2.375);

    const std::string expected =
        "Container\n"
        "  ID:                  " +
        id +
        "\n"
        "  Cgroup path:         /sys/fs/cgroup/docker/" +
        id +
        "\n\n"
        "Memory\n"
        "  Current:             1.00 MiB\n"
        "  High:                max\n"
        "  Max:                 2.00 MiB\n\n"
        "Events\n  " +
        std::string{kCumulativeEventCounterNote} +
        "\n"
        "  High:                0\n"
        "  Max:                 0\n"
        "  OOM:                 0\n"
        "  OOM kills:           3\n\n"
        "Composition\n"
        "  Anonymous:           0 B\n"
        "  File-backed:         0 B\n\n"
        "Swap\n"
        "  Current:             0 B\n\n"
        "Memory pressure\n  " +
        std::string{kPsiAverageNote} + "\n  " + std::string{kPsiTotalNote} +
        "\n"
        "  Some:                avg10=2.38%, avg60=0.00%, avg300=0.00%, total=0 µs\n"
        "  Full:                avg10=0.00%, avg60=0.00%, avg300=0.00%, total=0 µs\n";

    EXPECT_EQ(format_docker_container_detail(container), expected);
}

TEST(ContainersFormatter, KeepsEventAndPressureNotesWhenMetricsAreUnavailable) {
    const std::string id(64, 'd');
    const auto parsed_id = DockerContainerId::parse(id);
    ASSERT_TRUE(parsed_id.has_value());
    const CgroupMetricReadError error{.code = CgroupMetricReadErrorCode::file_open_failed,
                                      .source_name = "memory.events",
                                      .detail = "Unable to open metric."};
    DockerContainerMemorySnapshot container =
        make_container(id, 0, std::nullopt, std::nullopt, 0, 0.0);
    container.memory.events = {.high = std::unexpected(error),
                               .maximum = std::unexpected(error),
                               .oom = std::unexpected(error),
                               .oom_kill = std::unexpected(error)};
    container.memory.pressure = {.some = std::unexpected(error), .full = std::unexpected(error)};

    const std::string output = format_docker_container_detail(container);

    EXPECT_NE(output.find(std::string{kCumulativeEventCounterNote}), std::string::npos);
    EXPECT_NE(output.find(std::string{kPsiAverageNote}), std::string::npos);
    EXPECT_NE(output.find(std::string{kPsiTotalNote}), std::string::npos);
    EXPECT_NE(output.find("  OOM kills:           N/A"), std::string::npos);
    EXPECT_NE(output.find("  Some:                N/A"), std::string::npos);
    EXPECT_NE(output.find("Unavailable data"), std::string::npos);
}

TEST(ContainersFormatter, EscapesControlCharactersInTheDetailPath) {
    const std::string id(64, 'e');
    DockerContainerMemorySnapshot container =
        make_container(id, 0, std::nullopt, std::nullopt, 0, 0.0);
    container.cgroup_path = "/sys/fs/cgroup/docker/control\x1B[31m";

    const std::string output = format_docker_container_detail(container);

    EXPECT_NE(output.find("control\\x1B[31m"), std::string::npos);
    EXPECT_EQ(output.find('\x1B'), std::string::npos);
}

TEST(ContainersFormatter, DoesNotAddAssessmentLanguageToTheRawDetail) {
    const std::string id(64, 'f');
    const DockerContainerMemorySnapshot container =
        make_container(id, 0, std::nullopt, std::nullopt, 0, 0.0);

    const std::string output = format_docker_container_detail(container);

    for (const std::string_view forbidden :
         {"risk", "critical", "moderate", "severity", "healthy", "safe", "leak", "predict"}) {
        EXPECT_EQ(output.find(forbidden), std::string::npos);
    }
}

TEST(ContainersFormatter, DeduplicatesUnavailableDataCauses) {
    const std::string id(64, 'c');
    const auto parsed_id = DockerContainerId::parse(id);
    ASSERT_TRUE(parsed_id.has_value());
    const CgroupMetricReadError error{.code = CgroupMetricReadErrorCode::file_open_failed,
                                      .source_name = "memory.events",
                                      .detail = "Unable to open memory.events."};
    const DockerContainerMemorySnapshot container{
        .container_id = *parsed_id,
        .cgroup_path = "/sys/fs/cgroup/docker/" + id,
        .memory =
            {
                .current_memory = CgroupByteMetric{0},
                .limits = {.high = CgroupMemoryLimitMetric{std::nullopt},
                           .maximum = CgroupMemoryLimitMetric{std::nullopt}},
                .events = {.high = std::unexpected(error),
                           .maximum = std::unexpected(error),
                           .oom = std::unexpected(error),
                           .oom_kill = std::unexpected(error)},
                .composition = {.anonymous = CgroupByteMetric{0},
                                .file_backed = CgroupByteMetric{0}},
                .current_swap = CgroupByteMetric{0},
                .pressure = {.some = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}},
                             .full = CgroupMetric<CgroupPressureLine>{CgroupPressureLine{}}},
            },
    };

    const std::string output = format_docker_container_detail(container);

    EXPECT_NE(output.find("Unavailable data"), std::string::npos);
    EXPECT_EQ(output.find("memory.events: Unable to open memory.events."),
              output.rfind("memory.events: Unable to open memory.events."));
}

} // namespace
} // namespace memoptima::cli

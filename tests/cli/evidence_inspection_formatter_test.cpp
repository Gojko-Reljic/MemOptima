#include "cli/evidence_inspection_formatter.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace memoptima::cli {
namespace {

EvidenceInspectionContainerSummary make_container(std::string id, std::string path) {
    return {.container_id = std::move(id),
            .cgroup_path = std::move(path),
            .samples_seen = 3U,
            .first_seen_at_utc = "2026-11-13T12:00:00.000Z",
            .last_seen_at_utc = "2026-11-13T12:00:02.000Z",
            .unavailable_samples = 0U,
            .oom_kills = {.lower_bound = 2U, .compatible_interval_count = 2U},
            .oom_events = {.lower_bound = 0U, .compatible_interval_count = 2U},
            .max_events = {.lower_bound = 120U, .compatible_interval_count = 2U},
            .high_events = {.lower_bound = 0U, .compatible_interval_count = 2U},
            .complete_event_interval_count = 2U,
            .reset_observation_count = 0U};
}

EvidenceInspectionSummary make_summary(std::vector<EvidenceInspectionContainerSummary> containers) {
    return {.artifact_path = "/tmp/evidence.jsonl",
            .schema_version = 1U,
            .application_version = "0.11.0",
            .requested_sample_count = 3U,
            .requested_interval_ms = "1000",
            .completed_sample_count = 3U,
            .first_capture_at_utc = "2026-11-13T12:00:00.000Z",
            .last_capture_at_utc = "2026-11-13T12:00:02.000Z",
            .discovery_warning_count = 0U,
            .skipped_container_count = 0U,
            .incomplete = false,
            .terminal_outcome = "completed",
            .containers = std::move(containers)};
}

std::vector<std::string> lines(std::string_view value) {
    std::vector<std::string> result;
    std::size_t position{};
    while (position < value.size()) {
        const auto end = value.find('\n', position);
        if (end == std::string_view::npos)
            break;
        result.emplace_back(value.substr(position, end - position));
        position = end + 1U;
    }
    return result;
}

std::vector<std::string> words_lowercase(std::string_view value) {
    std::vector<std::string> words;
    std::string word;
    for (const unsigned char character : value) {
        if (std::isalpha(character) != 0) {
            word += static_cast<char>(std::tolower(character));
        } else if (!word.empty()) {
            words.push_back(std::move(word));
            word.clear();
        }
    }
    if (!word.empty())
        words.push_back(std::move(word));
    return words;
}

TEST(EvidenceInspectionFormatter, FormatsTheCompleteNeutralReport) {
    const auto output = format_evidence_inspection(make_summary({make_container(
        "aaaaaaaaaaaa1111111111111111111111111111111111111111111111111111", "/docker/a")}));

    EXPECT_EQ(
        output,
        "Evidence artifact\n\n"
        "Path: /tmp/evidence.jsonl\n"
        "Schema version: 1\n"
        "Application version: 0.11.0\n"
        "Requested samples: 3\n"
        "Requested interval: 1000 ms\n"
        "Completed samples: 3\n"
        "Completion: completed\n"
        "Discovery warnings: 0\n"
        "Skipped containers: 0\n\n"
        "First capture: 2026-11-13T12:00:00.000Z\n"
        "Last capture: 2026-11-13T12:00:02.000Z\n\n"
        "Containers\n"
        "CONTAINER     CGROUP PATH  SAMPLES  FIRST SEEN                LAST SEEN                 "
        "UNAVAILABLE SAMPLES\n"
        "aaaaaaaaaaaa  /docker/a          3  2026-11-13T12:00:00.000Z  2026-11-13T12:00:02.000Z  "
        "0\n\n"
        "Event observations during this session\n"
        "CONTAINER     CGROUP PATH  OOM KILLS  OOM EVENTS  MAX EVENTS  HIGH EVENTS  INTERVALS  "
        "RESETS\n"
        "aaaaaaaaaaaa  /docker/a         >= 2           0      >= 120            0          2  "
        "0\n\n"
        "Lower bounds are summed across compatible consecutive samples. Events before the first "
        "observation are not included. A decrease indicates a recreated cgroup; its new value is "
        "counted as a lower bound. A container restart between samples can hide events from the "
        "previous cgroup. Counts include descendant cgroups.\n"
        "INTERVALS: intervals in which all four counters were available. An individual counter can "
        "be based on more intervals when another counter was unavailable.\n\n"
        "This artifact also contains embedded point-in-time assessments written under the legacy "
        "schema-v1 rules. They are not used as evidence and are not summarized here.\n");
}

TEST(EvidenceInspectionFormatter, RendersUnavailableZeroAndPositiveCounterEvidence) {
    auto container = make_container(
        "bbbbbbbbbbbb1111111111111111111111111111111111111111111111111111", "/docker/b");
    container.oom_kills = {};
    container.oom_events = {.lower_bound = 0U, .compatible_interval_count = 4U};
    container.max_events = {.lower_bound = 7U, .compatible_interval_count = 4U};
    container.high_events = {};
    container.complete_event_interval_count = 1U;
    container.reset_observation_count = 2U;

    const auto output = format_evidence_inspection(make_summary({std::move(container)}));

    EXPECT_NE(output.find("N/A"), std::string::npos);
    EXPECT_NE(output.find(">= 7"), std::string::npos);
    EXPECT_NE(output.find("  2\n"), std::string::npos);
    EXPECT_NE(output.find("INTERVALS: intervals in which all four counters were available."),
              std::string::npos);
}

TEST(EvidenceInspectionFormatter, PreservesIdentityOrderAcrossBothTables) {
    const std::string id{"cccccccccccc1111111111111111111111111111111111111111111111111111"};
    const auto output = format_evidence_inspection(
        make_summary({make_container(id, "/docker/one"), make_container(id, "/docker/two")}));

    const auto first_container_path = output.find("/docker/one");
    const auto second_container_path = output.find("/docker/two");
    ASSERT_NE(first_container_path, std::string::npos);
    ASSERT_NE(second_container_path, std::string::npos);
    EXPECT_LT(first_container_path, second_container_path);
    const auto first_event_path = output.find("/docker/one", second_container_path + 1U);
    const auto second_event_path = output.find("/docker/two", first_event_path + 1U);
    ASSERT_NE(first_event_path, std::string::npos);
    ASSERT_NE(second_event_path, std::string::npos);
    EXPECT_LT(first_event_path, second_event_path);
    ASSERT_GE(first_container_path, 14U);
    ASSERT_GE(first_event_path, 14U);
    EXPECT_EQ(output.substr(first_container_path - 14U, 12U),
              output.substr(first_event_path - 14U, 12U));
}

TEST(EvidenceInspectionFormatter, EscapesUntrustedTextAndAvoidsForbiddenAssessmentWords) {
    auto summary = make_summary(
        {make_container("dddddddddddd1111111111111111111111111111111111111111111111111111",
                        "/docker/\x1b[2J\xE2\x80\xAE")});
    summary.artifact_path = "/tmp/\x1b-artifact";
    summary.application_version = "0.11.0\x1b";

    const auto output = format_evidence_inspection(summary);

    EXPECT_NE(output.find("\\x1B"), std::string::npos);
    EXPECT_NE(output.find("\\u{202E}"), std::string::npos);
    EXPECT_EQ(output.find('\x1b'), std::string::npos);
    const auto words = words_lowercase(output);
    for (const std::string_view forbidden :
         {"risk", "critical", "moderate", "severity", "healthy", "safe", "leak", "predict"})
        EXPECT_EQ(std::find(words.begin(), words.end(), forbidden), words.end());
    EXPECT_EQ(output.find("assessments written under the legacy schema-v1 rules"),
              output.rfind("assessments written under the legacy schema-v1 rules"));
}

TEST(EvidenceInspectionFormatter, OmitsEventTableWhenNoContainersExist) {
    const auto output = format_evidence_inspection(make_summary({}));

    EXPECT_NE(output.find("Containers\n  None\n"), std::string::npos);
    EXPECT_EQ(output.find("Event observations during this session"), std::string::npos);
    EXPECT_EQ(output.find("embedded point-in-time assessments"), std::string::npos);
}

TEST(EvidenceInspectionFormatter, KeepsTheEventTableWhenNoCounterHasAnInterval) {
    auto container = make_container(
        "eeeeeeeeeeee1111111111111111111111111111111111111111111111111111", "/docker/e");
    container.oom_kills = {};
    container.oom_events = {};
    container.max_events = {};
    container.high_events = {};
    container.complete_event_interval_count = 0U;

    const auto output = format_evidence_inspection(make_summary({std::move(container)}));

    EXPECT_NE(output.find("Event observations during this session"), std::string::npos);
    EXPECT_NE(output.find("N/A"), std::string::npos);
}

TEST(EvidenceInspectionFormatter, LeavesNoTrailingWhitespaceInRows) {
    const auto output = format_evidence_inspection(make_summary({make_container(
        "ffffffffffff1111111111111111111111111111111111111111111111111111", "/docker/f")}));

    for (const auto &line : lines(output))
        EXPECT_FALSE(line.ends_with(' '));
}

} // namespace
} // namespace memoptima::cli

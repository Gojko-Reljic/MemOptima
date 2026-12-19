#include <memoptima/evidence_inspector.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <unistd.h>

namespace memoptima {
namespace {

using Json = nlohmann::ordered_json;

Json metric(const std::optional<std::uint64_t> value) {
    return value.has_value() ? Json(std::to_string(*value)) : Json(nullptr);
}

Json container(std::string id, std::string cgroup_path, const std::optional<std::uint64_t> current,
               const std::optional<std::uint64_t> high, const std::optional<std::uint64_t> maximum,
               const std::optional<std::uint64_t> oom, const std::optional<std::uint64_t> oom_kill,
               std::string risk = "low") {
    return Json{{"container_id", std::move(id)},
                {"cgroup_path", std::move(cgroup_path)},
                {"memory",
                 {{"current_bytes", metric(current)},
                  {"high_bytes", "max"},
                  {"max_bytes", "max"},
                  {"events",
                   {{"high", metric(high)},
                    {"max", metric(maximum)},
                    {"oom", metric(oom)},
                    {"oom_kill", metric(oom_kill)}}},
                  {"stat", {{"anonymous_bytes", "0"}, {"file_backed_bytes", "0"}}},
                  {"swap_current_bytes", "0"},
                  {"psi", {{"some", nullptr}, {"full", nullptr}}},
                  {"unavailable_metrics", Json::array()}}},
                {"assessment",
                 {{"overall_risk", std::move(risk)},
                  {"coverage", "complete"},
                  {"findings", Json::array()},
                  {"unavailable_evidence", Json::array()}}}};
}

Json sample(const std::uint32_t sequence, std::string captured_at, Json containers) {
    return Json{{"record_type", "sample"},
                {"schema_version", 1},
                {"sample_sequence", sequence},
                {"planned_offset_ms", "0"},
                {"captured_at_utc", std::move(captured_at)},
                {"schedule_delay_ms", "0"},
                {"skipped_container_count", "0"},
                {"discovery_warnings", Json::array()},
                {"containers", std::move(containers)}};
}

std::filesystem::path write_artifact(const std::string_view name,
                                     const std::vector<Json> &samples) {
    const auto path =
        std::filesystem::temp_directory_path() /
        ("memoptima-inspect-" + std::string{name} + "-" + std::to_string(::getpid()) + ".jsonl");
    std::ofstream output{path};
    output << Json{{"record_type", "session_start"},
                   {"schema_version", 1},
                   {"application_version", "0.11.0"},
                   {"started_at_utc", "2026-11-13T12:00:00.000Z"},
                   {"requested_sample_count", samples.size()},
                   {"requested_interval_ms", "100"},
                   {"output_max_bytes", "536870912"},
                   {"output_permissions_octal", "0600"},
                   {"flush_after_each_record", true},
                   {"host_identifiers_included", false}}
                  .dump()
           << '\n';
    for (const auto &value : samples)
        output << value.dump() << '\n';
    output << Json{{"record_type", "session_end"},
                   {"schema_version", 1},
                   {"outcome", "completed"},
                   {"completed_sample_count", samples.size()},
                   {"ended_at_utc", "2026-11-13T12:10:00.000Z"},
                   {"failure", nullptr}}
                  .dump()
           << '\n';
    return path;
}

std::vector<Json> v2_records() {
    std::ifstream input{MEMOPTIMA_V2_FIXTURE};
    std::vector<Json> records;
    std::string line;
    while (std::getline(input, line))
        records.push_back(Json::parse(line));
    return records;
}

auto inspect_v2_records(const std::vector<Json> &records) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("memoptima-inspect-v2-" + std::to_string(::getpid()) + ".jsonl");
    {
        std::ofstream output{path};
        for (const auto &record : records)
            output << record.dump() << '\n';
    }
    auto result = inspect_evidence_artifact(path);
    std::filesystem::remove(path);
    return result;
}

TEST(EvidenceInspector, CountsAllV2SignalStatesWithoutMixingEventSources) {
    const auto result = inspect_evidence_artifact(MEMOPTIMA_V2_FIXTURE);
    ASSERT_TRUE(result.has_value()) << result.error().detail;
    EXPECT_EQ(result->schema_version, 2U);
    EXPECT_EQ(result->skipped_container_count, 10U);
    ASSERT_TRUE(result->schema_v2.has_value());
    const auto &v2 = *result->schema_v2;
    EXPECT_EQ(v2.invalid_container_id_entry_count, 4U);
    EXPECT_EQ(v2.container_limit_omitted_entry_count, 6U);
    ASSERT_EQ(result->containers.size(), 1U);
    EXPECT_EQ(result->containers.front().unavailable_samples, 0U);
    EXPECT_EQ(result->containers.front().complete_event_interval_count, 1U);
    ASSERT_EQ(v2.signals.size(), 37U);
    using Metric = artifact::ArtifactMemoryMetric;
    for (std::size_t i = 0; i < v2.signals.size(); ++i) {
        SCOPED_TRACE(i);
        const auto metric = static_cast<Metric>(i);
        const bool local =
            metric >= Metric::events_local_low && metric <= Metric::events_local_oom_group_kill;
        const auto &row = v2.signals[i];
        EXPECT_EQ(row.observed, local || metric == Metric::psi_full ? 1U : 2U);
        EXPECT_EQ(row.not_exposed, metric == Metric::psi_full ? 1U : 0U);
        EXPECT_EQ(row.unavailable, local ? 1U : 0U);
    }
}

TEST(EvidenceInspector, CountsZeroAndIgnoresAbsentContainersInIncompleteV2Session) {
    auto records = v2_records();
    records.at(1)["containers"][0]["memory"]["current_bytes"] = "0";
    auto other = records.at(1).at("containers").at(0);
    other["cgroup_path"] = "/another/path";
    records.at(1)["containers"].push_back(other);
    records.at(2)["containers"] = Json::array();
    records.pop_back();
    const auto result = inspect_v2_records(records);
    ASSERT_TRUE(result.has_value()) << result.error().detail;
    EXPECT_TRUE(result->incomplete);
    EXPECT_EQ(result->containers.size(), 2U);
    ASSERT_TRUE(result->schema_v2.has_value());
    for (const auto &row : result->schema_v2->signals)
        EXPECT_EQ(row.observed, 2U);
}

TEST(EvidenceInspector, V2RejectsCountOverflowAndDuplicateIdentities) {
    auto records = v2_records();
    records.at(1)["invalid_container_id_entry_count"] = "18446744073709551612";
    const auto overflow = inspect_v2_records(records);
    ASSERT_FALSE(overflow.has_value());
    EXPECT_NE(overflow.error().detail.find("cannot be aggregated safely"), std::string::npos);
    records = v2_records();
    const auto duplicate = records.at(1).at("containers").at(0);
    records.at(1)["containers"].push_back(duplicate);
    const auto repeated = inspect_v2_records(records);
    ASSERT_FALSE(repeated.has_value());
    EXPECT_NE(repeated.error().detail.find("more than once"), std::string::npos);
}

TEST(EvidenceInspector, SummarizesCompletedAndIncompleteArtifacts) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("memoptima-inspect-" + std::to_string(::getpid()) + ".jsonl");
    {
        std::ofstream output{path};
        output
            << R"({"record_type":"session_start","schema_version":1,"application_version":"0.4.0","started_at_utc":"2026-11-13T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
            << '\n';
        output
            << R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})"
            << '\n';
        output
            << R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":1,"ended_at_utc":"2026-11-13T12:00:00.100Z","failure":null})"
            << '\n';
    }
    const auto completed = inspect_evidence_artifact(path);
    ASSERT_TRUE(completed.has_value());
    EXPECT_FALSE(completed->incomplete);
    EXPECT_EQ(completed->schema_version, 1U);
    EXPECT_FALSE(completed->schema_v2.has_value());
    EXPECT_EQ(completed->requested_interval_ms, "100");
    EXPECT_EQ(completed->completed_sample_count, 1U);
    EXPECT_EQ(completed->first_capture_at_utc, "2026-11-13T12:00:00.000Z");
    EXPECT_EQ(completed->last_capture_at_utc, "2026-11-13T12:00:00.000Z");
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, PreservesUserPathSemanticsForSymlinkDirectoryPaths) {
    const auto directory = std::filesystem::temp_directory_path() /
                           ("memoptima-inspect-directory-" + std::to_string(::getpid()));
    const auto linked_directory = std::filesystem::temp_directory_path() /
                                  ("memoptima-inspect-link-" + std::to_string(::getpid()));
    ASSERT_TRUE(std::filesystem::create_directory(directory));
    {
        std::ofstream output{directory / "artifact.jsonl"};
        output
            << R"({"record_type":"session_start","schema_version":1,"application_version":"0.11.0","started_at_utc":"2026-11-13T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
            << '\n';
        output
            << R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})"
            << '\n';
        output
            << R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":1,"ended_at_utc":"2026-11-13T12:00:00.100Z","failure":null})"
            << '\n';
    }
    std::error_code symlink_error;
    std::filesystem::create_directory_symlink(directory, linked_directory, symlink_error);
    ASSERT_FALSE(symlink_error) << symlink_error.message();

    const auto inspected = inspect_evidence_artifact(linked_directory / "artifact.jsonl");

    ASSERT_TRUE(inspected.has_value()) << inspected.error().detail;
    EXPECT_EQ(inspected->completed_sample_count, 1U);
    std::filesystem::remove(linked_directory);
    std::filesystem::remove_all(directory);
}

TEST(EvidenceInspector, PreservesValidSamplesWhenTheTerminalRecordIsMissing) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("memoptima-incomplete-" + std::to_string(::getpid()) + ".jsonl");
    {
        std::ofstream output{path};
        output
            << R"({"record_type":"session_start","schema_version":1,"application_version":"0.5.0","started_at_utc":"2026-11-13T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
            << '\n';
        output
            << R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})"
            << '\n';
    }
    const auto incomplete = inspect_evidence_artifact(path);
    ASSERT_TRUE(incomplete.has_value());
    EXPECT_TRUE(incomplete->incomplete);
    EXPECT_EQ(incomplete->completed_sample_count, 1U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, BoundsValidationDiagnosticsAcrossMultipleLines) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("memoptima-invalid-" + std::to_string(::getpid()) + ".jsonl");
    {
        std::ofstream output{path};
        for (int line{}; line < 25; ++line)
            output << "{\n";
    }

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_FALSE(inspected.has_value());
    EXPECT_EQ(std::count(inspected.error().detail.begin(), inspected.error().detail.end(), '\n'),
              19);
    EXPECT_TRUE(inspected.error().detail.starts_with("Line 1 at $"));
    EXPECT_NE(inspected.error().detail.find("Line 20 at $"), std::string::npos);
    EXPECT_EQ(inspected.error().detail.find("Line 21 at $"), std::string::npos);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, RejectsCompletedSessionMissingRequestedSamples) {
    const auto path = std::filesystem::temp_directory_path() /
                      ("memoptima-incomplete-completed-" + std::to_string(::getpid()) + ".jsonl");
    {
        std::ofstream output{path};
        output
            << R"({"record_type":"session_start","schema_version":1,"application_version":"0.5.0","started_at_utc":"2026-11-13T12:00:00.000Z","requested_sample_count":2,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
            << '\n';
        output
            << R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":0,"ended_at_utc":"2026-11-13T12:00:00.100Z","failure":null})"
            << '\n';
    }

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_FALSE(inspected.has_value());
    EXPECT_NE(inspected.error().detail.find("must contain every requested sample"),
              std::string::npos);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, DerivesPerCounterLowerBoundsAndResetObservations) {
    const std::string id(64, 'a');
    const auto path = write_artifact(
        "event-observations",
        {sample(1, "2026-11-13T12:00:00.000Z",
                Json::array({container(id, "/docker/a", 10, 0, 0, 0, 0, "critical")})),
         sample(2, "2026-11-13T12:00:01.000Z",
                Json::array({container(id, "/docker/a", 11, 1, 10, 0, 2)})),
         sample(3, "2026-11-13T12:00:02.000Z",
                Json::array({container(id, "/docker/a", 12, std::nullopt, 3, 0, 5)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    const auto &summary = inspected->containers.front();
    EXPECT_EQ(summary.container_id, id);
    EXPECT_EQ(summary.cgroup_path, "/docker/a");
    EXPECT_EQ(summary.samples_seen, 3U);
    EXPECT_EQ(summary.first_seen_at_utc, "2026-11-13T12:00:00.000Z");
    EXPECT_EQ(summary.last_seen_at_utc, "2026-11-13T12:00:02.000Z");
    EXPECT_EQ(summary.unavailable_samples, 1U);
    EXPECT_EQ(summary.oom_kills, (EvidenceInspectionEventCounterSummary{
                                     .lower_bound = 5U, .compatible_interval_count = 2U}));
    EXPECT_EQ(summary.oom_events, (EvidenceInspectionEventCounterSummary{
                                      .lower_bound = 0U, .compatible_interval_count = 2U}));
    EXPECT_EQ(summary.max_events, (EvidenceInspectionEventCounterSummary{
                                      .lower_bound = 13U, .compatible_interval_count = 2U}));
    EXPECT_EQ(summary.high_events, (EvidenceInspectionEventCounterSummary{
                                       .lower_bound = 1U, .compatible_interval_count = 1U}));
    EXPECT_EQ(summary.complete_event_interval_count, 1U);
    EXPECT_EQ(summary.reset_observation_count, 1U);
    EXPECT_TRUE(summary.oom_kills.has_interval_evidence());
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, AddsTheNewCounterValueAfterResetBeforeLaterGrowth) {
    const std::string id(64, 'b');
    const auto path = write_artifact(
        "reset-then-growth", {sample(1, "2026-11-13T12:00:00.000Z",
                                     Json::array({container(id, "/docker/g", 1, 0, 0, 0, 5)})),
                              sample(2, "2026-11-13T12:00:01.000Z",
                                     Json::array({container(id, "/docker/g", 1, 0, 0, 0, 2)})),
                              sample(3, "2026-11-13T12:00:02.000Z",
                                     Json::array({container(id, "/docker/g", 1, 0, 0, 0, 4)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    EXPECT_EQ(inspected->containers.front().oom_kills,
              (EvidenceInspectionEventCounterSummary{.lower_bound = 4U,
                                                     .compatible_interval_count = 2U}));
    EXPECT_EQ(inspected->containers.front().reset_observation_count, 1U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, CannotDetectAnEqualCounterRestart) {
    const std::string id(64, 'c');
    // A cgroup recreated between these samples can have recorded events before returning to zero.
    const auto path =
        write_artifact("undetectable-equal-reset",
                       {sample(1, "2026-11-13T12:00:00.000Z",
                               Json::array({container(id, "/docker/h", 1, 0, 0, 0, 0)})),
                        sample(2, "2026-11-13T12:00:01.000Z",
                               Json::array({container(id, "/docker/h", 1, 0, 0, 0, 0)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    EXPECT_EQ(inspected->containers.front().oom_kills,
              (EvidenceInspectionEventCounterSummary{.lower_bound = 0U,
                                                     .compatible_interval_count = 1U}));
    EXPECT_EQ(inspected->containers.front().reset_observation_count, 0U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, DoesNotCountUnavailableContextMetricsAsUnavailableSamples) {
    const std::string id(64, 'f');
    const auto path =
        write_artifact("context-unavailability",
                       {sample(1, "2026-11-13T12:00:00.000Z",
                               Json::array({container(id, "/docker/context", 10, 0, 0, 0, 0)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    EXPECT_EQ(inspected->containers.front().unavailable_samples, 0U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, TreatsAbsenceAndNonIncreasingTimeAsContinuityBreaks) {
    const std::string id(64, 'b');
    const auto path = write_artifact(
        "continuity", {sample(1, "2026-11-13T12:00:00.000Z",
                              Json::array({container(id, "/docker/b", 1, 0, 0, 0, 0)})),
                       sample(2, "2026-11-13T12:00:01.000Z", Json::array()),
                       sample(3, "2026-11-13T12:00:02.000Z",
                              Json::array({container(id, "/docker/b", 1, 8, 8, 8, 8)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    EXPECT_FALSE(inspected->containers.front().oom_kills.has_interval_evidence());
    EXPECT_EQ(inspected->containers.front().complete_event_interval_count, 0U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, TreatsNonIncreasingCaptureTimeAsContinuityBreak) {
    const std::string id(64, 'c');
    const auto path = write_artifact(
        "non-increasing-time", {sample(1, "2026-11-13T12:00:01.000Z",
                                       Json::array({container(id, "/docker/c", 1, 0, 0, 0, 0)})),
                                sample(2, "2026-11-13T12:00:01.000Z",
                                       Json::array({container(id, "/docker/c", 1, 1, 1, 1, 1)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    EXPECT_FALSE(inspected->containers.front().oom_kills.has_interval_evidence());
    EXPECT_EQ(inspected->containers.front().reset_observation_count, 0U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, SeparatesIdentitiesByPathAndNormalizesContainerIds) {
    const std::string lower(64, 'c');
    std::string upper = lower;
    std::ranges::transform(upper, upper.begin(), [](const unsigned char character) {
        return static_cast<char>(std::toupper(character));
    });
    const auto path = write_artifact(
        "identity", {sample(1, "2026-11-13T12:00:00.000Z",
                            Json::array({container(upper, "/docker/one", 1, 0, 0, 0, 0),
                                         container(lower, "/docker/two", 1, 0, 0, 0, 0)})),
                     sample(2, "2026-11-13T12:00:01.000Z",
                            Json::array({container(lower, "/docker/one", 1, 0, 0, 0, 3),
                                         container(lower, "/docker/two", 1, 0, 0, 0, 5)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 2U);
    EXPECT_EQ(inspected->containers[0].container_id, lower);
    EXPECT_EQ(inspected->containers[0].cgroup_path, "/docker/one");
    EXPECT_EQ(inspected->containers[0].oom_kills.lower_bound, 3U);
    EXPECT_EQ(inspected->containers[1].cgroup_path, "/docker/two");
    EXPECT_EQ(inspected->containers[1].oom_kills.lower_bound, 5U);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, PreservesUntrustedCgroupPathForLaterTerminalEscaping) {
    const std::string id(64, 'd');
    const std::string cgroup_path{"/docker/\x1b[2J"};
    const auto path = write_artifact(
        "untrusted-path", {sample(1, "2026-11-13T12:00:00.000Z",
                                  Json::array({container(id, cgroup_path, 1, 0, 0, 0, 0)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_TRUE(inspected.has_value());
    ASSERT_EQ(inspected->containers.size(), 1U);
    EXPECT_EQ(inspected->containers.front().cgroup_path, cgroup_path);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, RejectsDuplicateFullIdentityInOneSample) {
    const std::string id(64, 'd');
    const auto path = write_artifact(
        "duplicate-identity", {sample(1, "2026-11-13T12:00:00.000Z",
                                      Json::array({container(id, "/docker/d", 1, 0, 0, 0, 0),
                                                   container(id, "/docker/d", 1, 0, 0, 0, 0)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_FALSE(inspected.has_value());
    EXPECT_NE(inspected.error().detail.find("identity occurs more than once"), std::string::npos);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, RejectsEventLowerBoundOverflow) {
    const std::string id(64, 'e');
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    const auto path = write_artifact(
        "event-overflow", {sample(1, "2026-11-13T12:00:00.000Z",
                                  Json::array({container(id, "/docker/e", 1, 0, 0, 0, 0)})),
                           sample(2, "2026-11-13T12:00:01.000Z",
                                  Json::array({container(id, "/docker/e", 1, 0, 0, 0, maximum)})),
                           sample(3, "2026-11-13T12:00:02.000Z",
                                  Json::array({container(id, "/docker/e", 1, 0, 0, 0, 0)})),
                           sample(4, "2026-11-13T12:00:03.000Z",
                                  Json::array({container(id, "/docker/e", 1, 0, 0, 0, maximum)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_FALSE(inspected.has_value());
    EXPECT_NE(inspected.error().detail.find("event lower bound cannot be aggregated safely"),
              std::string::npos);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, RejectsEventLowerBoundOverflowWhenAddingAResetValue) {
    const std::string id(64, 'd');
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    const auto path = write_artifact(
        "reset-event-overflow",
        {sample(1, "2026-11-13T12:00:00.000Z",
                Json::array({container(id, "/docker/i", 1, 0, 0, 0, 0)})),
         sample(2, "2026-11-13T12:00:01.000Z",
                Json::array({container(id, "/docker/i", 1, 0, 0, 0, maximum)})),
         sample(3, "2026-11-13T12:00:02.000Z",
                Json::array({container(id, "/docker/i", 1, 0, 0, 0, maximum - 1U)}))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_FALSE(inspected.has_value());
    EXPECT_NE(inspected.error().detail.find("event lower bound cannot be aggregated safely"),
              std::string::npos);
    std::filesystem::remove(path);
}

TEST(EvidenceInspector, RejectsMoreThanMaximumDistinctIdentities) {
    Json first_sample_containers = Json::array();
    Json second_sample_containers = Json::array();
    for (std::uint32_t index{}; index < 4097U; ++index) {
        std::string id(64, '0');
        std::uint32_t encoded = index;
        for (std::size_t position{}; position < 8U; ++position) {
            constexpr std::string_view hexadecimal{"0123456789abcdef"};
            id[63U - position] = hexadecimal[encoded & 0xFU];
            encoded >>= 4U;
        }
        Json observation =
            container(std::move(id), "/docker/" + std::to_string(index), 1, 0, 0, 0, 0);
        if (index < 4096U) {
            first_sample_containers.push_back(std::move(observation));
        } else {
            second_sample_containers.push_back(std::move(observation));
        }
    }
    const auto path = write_artifact(
        "identity-limit",
        {sample(1, "2026-11-13T12:00:00.000Z", std::move(first_sample_containers)),
         sample(2, "2026-11-13T12:00:01.000Z", std::move(second_sample_containers))});

    const auto inspected = inspect_evidence_artifact(path);

    ASSERT_FALSE(inspected.has_value());
    EXPECT_NE(inspected.error().detail.find("more than 4096 distinct container identities"),
              std::string::npos);
    std::filesystem::remove(path);
}

} // namespace
} // namespace memoptima

#include "cli/evidence_inspection_json.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <limits>
#include <sstream>

namespace memoptima::cli {
namespace {
constexpr auto kMax = std::numeric_limits<std::uint64_t>::max();

EvidenceInspectionSummary sample() {
    EvidenceInspectionSummary s{};
    s.artifact_path = "f";
    s.schema_version = 1;
    s.application_version = "legacy build";
    s.requested_interval_ms = "0";
    s.requested_sample_count = 3;
    s.completed_sample_count = 3;
    s.terminal_outcome = "completed";
    s.first_capture_at_utc = "2024-02-29T23:59:59.999Z";
    s.last_capture_at_utc = "2024-02-28T00:00:00.000Z";
    auto &r = s.containers.emplace_back();
    r.container_id = std::string(64, 'a');
    r.cgroup_path = "/docker/test";
    r.samples_seen = 3;
    r.first_seen_at_utc = s.first_capture_at_utc;
    r.last_seen_at_utc = s.last_capture_at_utc;
    return s;
}

void rejects(const EvidenceInspectionSummary &s) {
    std::ostringstream out;
    EXPECT_EQ(write_evidence_inspection_json(out, s), std::unexpected(JsonError::encoding));
    EXPECT_TRUE(out.str().empty());
}

TEST(EvidenceInspectionJson, PreservesUnsupportedZeroAndWideBoundsWithPartialResets) {
    auto s = sample();
    auto &r = s.containers.front();
    r.unavailable_samples = 1;
    r.oom_kills = {kMax, 1};
    r.high_events = {0, 1};
    r.reset_observation_count = 1;
    s.discovery_warning_count = kMax;
    s.requested_interval_ms = std::to_string(kMax);
    std::ostringstream out;
    ASSERT_TRUE(write_evidence_inspection_json(out, s));
    const auto data = nlohmann::json::parse(out.str()).at("data");
    const auto &row = data.at("containers").at(0);
    EXPECT_EQ(row.at("oom_kills").at("lower_bound").get<std::string>(), std::to_string(kMax));
    EXPECT_EQ(row.at("high_events").at("lower_bound").get<std::string>(), "0");
    EXPECT_TRUE(row.at("max_events").at("lower_bound").is_null());
    EXPECT_EQ(row.at("reset_observation_count").get<unsigned>(), 1U);
    EXPECT_EQ(data.at("discovery_warning_count").get<std::string>(), std::to_string(kMax));
    EXPECT_EQ(data.at("first_capture_at_utc").get<std::string>(), s.first_capture_at_utc);
}

TEST(EvidenceInspectionJson, ChecksSessionMetadataAndTerminalStates) {
    for (const auto *interval : {"", "00", "1s", "-1", "18446744073709551616"}) {
        auto s = sample();
        s.requested_interval_ms = interval;
        rejects(s);
    }
    for (const auto &version : {std::string{}, std::string(65, 'v'), std::string("b\n")}) {
        auto s = sample();
        s.application_version = version;
        rejects(s);
    }
    auto s = sample();
    s.terminal_outcome = "unknown";
    rejects(s);
    s.terminal_outcome.clear();
    rejects(s);
    s.terminal_outcome = "completed";
    s.incomplete = true;
    rejects(s);
    s.incomplete = false;
    s.requested_sample_count = 4;
    rejects(s);
    s.requested_sample_count = 2;
    rejects(s);
    s = sample();
    s.schema_version = 3;
    rejects(s);
    s.schema_version = 2;
    rejects(s);
    s.schema_version = 1;
    s.schema_v2.emplace();
    rejects(s);
    s = sample();
    s.artifact_path = std::string(4096, 'f');
    rejects(s);
    s = sample();
    s.first_capture_at_utc.clear();
    rejects(s);
    s = sample();
    s.completed_sample_count = 0;
    s.terminal_outcome = "failed";
    rejects(s);
}

TEST(EvidenceInspectionJson, RejectsInvalidCalendarAndClockValues) {
    for (const auto *stamp :
         {"2023-02-29T00:00:00.000Z", "2024-02-29T24:00:00.000Z", "2024-02-29T00:60:00.000Z",
          "2024-02-29T00:00:60.000Z", "2024-02-29T00:00:00.00xZ", "2024-02-29"}) {
        auto s = sample();
        s.containers.front().last_seen_at_utc = stamp;
        rejects(s);
        s = sample();
        s.first_capture_at_utc = stamp;
        rejects(s);
    }
}

TEST(EvidenceInspectionJson, EnforcesIdentityOrderAndTextDomain) {
    auto s = sample();
    s.containers.front().cgroup_path = "";
    auto next = s.containers.front();
    next.cgroup_path = std::string("\0/a", 3);
    s.containers.push_back(next);
    next.cgroup_path = "é";
    s.containers.push_back(next);
    std::ostringstream out;
    ASSERT_TRUE(write_evidence_inspection_json(out, s));
    EXPECT_NE(out.str().find("\\u0000/a"), std::string::npos);
    EXPECT_NE(out.str().find("\\u00E9"), std::string::npos);
    s.containers.back().cgroup_path = "";
    rejects(s);
    s.containers.back() = s.containers[1];
    rejects(s);
    s.containers.back().cgroup_path = "\xff";
    rejects(s);
    s.containers.back().cgroup_path = std::string(4097, 'x');
    rejects(s);
    s = sample();
    s.containers.front().container_id = std::string(64, 'A');
    rejects(s);
    s = sample();
    s.containers.front().container_id = std::string(63, 'a');
    rejects(s);
}

TEST(EvidenceInspectionJson, ChecksSupportCountsBeforeEmission) {
    auto s = sample();
    auto &r = s.containers.front();
    r.samples_seen = 0;
    rejects(s);
    r.samples_seen = 4;
    rejects(s);
    r.samples_seen = 1;
    rejects(s);
    r.samples_seen = 3;
    r.unavailable_samples = 4;
    rejects(s);
    r.unavailable_samples = 0;
    r.oom_events = {1, 0};
    rejects(s);
    r.oom_events = {0, 3};
    rejects(s);
    r.oom_events = {0, 1};
    r.complete_event_interval_count = 1;
    rejects(s);
    r.complete_event_interval_count = 0;
    r.reset_observation_count = 2;
    rejects(s);
    r.max_events = {0, 2};
    r.reset_observation_count = 3;
    rejects(s);
}

TEST(EvidenceInspectionJson, ValidatesAllCoverageCountsWithoutOverflow) {
    auto s = sample();
    s.schema_version = 2;
    auto &v = s.schema_v2.emplace();
    s.skipped_container_count = kMax;
    v.container_limit_omitted_entry_count = kMax - 1;
    v.invalid_container_id_entry_count = 1;
    v.signals.fill({1, 1, 1});
    std::ostringstream out;
    ASSERT_TRUE(write_evidence_inspection_json(out, s));
    const auto coverage = nlohmann::json::parse(out.str()).at("data").at("schema_v2");
    ASSERT_EQ(coverage.at("signals").size(), 37U);
    for (const auto &row : coverage.at("signals")) {
        for (const auto *field : {"observed", "not_exposed", "unavailable"}) {
            EXPECT_EQ(row.at(field).get<std::string>(), "1");
        }
    }
    v.signals.back() = {kMax, 4, 0};
    rejects(s);
    v.signals.back() = {1, kMax, 3};
    rejects(s);
    v.signals.back() = {1, 1, 0};
    rejects(s);
    v.signals.back() = {1, 1, 1};
    v.invalid_container_id_entry_count = 2;
    rejects(s);
    s.skipped_container_count = 0;
    rejects(s);
}

TEST(EvidenceInspectionJson, EnforcesInclusiveSizeAndRejectsLateOverflow) {
    static_assert(kInspectionJsonLimit == 104899840);
    auto s = sample();
    s.artifact_path = std::string(4095, '\n');
    s.containers.front().cgroup_path = std::string(4096, '\n');
    std::ostringstream out;
    const auto size = write_evidence_inspection_json(out, s);
    ASSERT_TRUE(size);
    EXPECT_EQ(*size, out.str().size());
    std::ostringstream exact;
    EXPECT_EQ(write_evidence_inspection_json(exact, s, *size), size);
    EXPECT_EQ(exact.str(), out.str());
    std::ostringstream short_out;
    EXPECT_EQ(write_evidence_inspection_json(short_out, s, *size - 1),
              std::unexpected(JsonError::size_limit));
    EXPECT_TRUE(short_out.str().empty());
    s.containers.resize(4097);
    rejects(s);
}
} // namespace
} // namespace memoptima::cli

#include "sampling/schema_v2_serializer.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace memoptima::sampling::detail {
namespace {

using Json = nlohmann::json;

template <typename Enum> [[nodiscard]] constexpr std::size_t index(const Enum value) {
    return static_cast<std::size_t>(value);
}

[[nodiscard]] DockerContainerId container_id() {
    const auto result = DockerContainerId::parse(std::string(64U, 'a'));
    EXPECT_TRUE(result.has_value());
    return *result;
}

[[nodiscard]] SchemaV2MemoryModel memory_model() {
    SchemaV2MemoryModel memory{};
    memory.signals[index(artifact::ArtifactMemoryMetric::min_bytes)] =
        artifact::ArtifactFiniteOrUnlimitedMemoryLimit{
            .kind = artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::unlimited};
    memory.signals[index(artifact::ArtifactMemoryMetric::high_bytes)] =
        artifact::ArtifactFiniteOrUnlimitedMemoryLimit{
            .kind = artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::finite, .bytes = 4096U};
    memory.signals[index(artifact::ArtifactMemoryMetric::psi_some)] =
        evidence::ArtifactPsiMeasurement{.average_10_centipercent = 125U,
                                         .average_60_centipercent = 250U,
                                         .average_300_centipercent = 375U,
                                         .total_microseconds = 99U};
    memory.signals[index(artifact::ArtifactMemoryMetric::events_local_oom_group_kill)] =
        evidence::ArtifactMemoryMetricNotExposed{
            .metric = artifact::ArtifactMemoryMetric::events_local_oom_group_kill};
    memory.not_exposed_metrics = {artifact::ArtifactMemoryMetric::events_local_oom_group_kill};
    memory.signals[index(artifact::ArtifactMemoryMetric::swap_events_fail)] =
        evidence::ArtifactMemoryMetricUnavailable{
            .source = artifact::ArtifactMemorySource::memory_swap_events};
    memory.unavailable_sources = {
        {.source = artifact::ArtifactMemorySource::memory_swap_events,
         .code = artifact::ArtifactUnavailableSourceCode::not_found,
         .detail = "This private model detail must not become a wire-format message."},
    };
    return memory;
}

TEST(SchemaV2Serializer, SerializesSessionBoundariesWithTheSecondSchemaVersion) {
    const auto count = SamplingCount::create(3U);
    const auto interval = SamplingInterval::create(std::chrono::seconds{2});
    ASSERT_TRUE(count.has_value());
    ASSERT_TRUE(interval.has_value());

    const auto start = serialize_schema_v2_session_start(
        *count, *interval, std::chrono::system_clock::time_point{std::chrono::milliseconds{123}});
    ASSERT_TRUE(start.has_value());
    const Json start_record = Json::parse(*start);
    EXPECT_EQ(start_record.at("record_type"), "session_start");
    EXPECT_EQ(start_record.at("schema_version"), 2);
    EXPECT_EQ(start_record.at("requested_interval_ms"), "2000");

    const auto end = serialize_schema_v2_session_end(
        SamplingSessionOutcome::completed, 3U,
        std::chrono::system_clock::time_point{std::chrono::milliseconds{456}}, std::nullopt);
    ASSERT_TRUE(end.has_value());
    const Json end_record = Json::parse(*end);
    EXPECT_EQ(end_record.at("record_type"), "session_end");
    EXPECT_EQ(end_record.at("schema_version"), 2);
    EXPECT_EQ(end_record.at("outcome"), "completed");
}

TEST(SchemaV2Serializer, SerializesTheCompleteMemoryShapeAndSourceDiagnostics) {
    const auto sequence = SamplingCount::create(2U);
    ASSERT_TRUE(sequence.has_value());
    const SchemaV2SampleRecord sample{
        .sequence = *sequence,
        .planned_offset = std::chrono::seconds{5},
        .captured_at = std::chrono::system_clock::time_point{std::chrono::milliseconds{123456789}},
        .schedule_delay = std::chrono::milliseconds{17},
        .containers = {{.container_id = container_id(),
                        .cgroup_path = "/sys/fs/cgroup/docker/" + std::string(64U, 'a'),
                        .memory = memory_model()}},
        .invalid_container_id_entry_count = 2U,
        .container_limit_omitted_entry_count = 3U,
        .discovery_warnings = {},
    };

    const auto serialized = serialize_schema_v2_sample(sample);

    ASSERT_TRUE(serialized.has_value());
    const Json record = Json::parse(*serialized);
    EXPECT_EQ(record.at("record_type"), "sample");
    EXPECT_EQ(record.at("schema_version"), 2);
    EXPECT_EQ(record.at("invalid_container_id_entry_count"), "2");
    EXPECT_EQ(record.at("container_limit_omitted_entry_count"), "3");
    ASSERT_EQ(record.at("containers").size(), 1U);
    const Json &container = record.at("containers").front();
    EXPECT_FALSE(container.contains("assessment"));
    const Json &memory = container.at("memory");
    EXPECT_EQ(memory.size(), 13U);
    EXPECT_EQ(memory.at("current_bytes"), "0");
    EXPECT_EQ(memory.at("min_bytes"), "max");
    EXPECT_EQ(memory.at("high_bytes"), "4096");
    EXPECT_EQ(memory.at("events_local").at("oom_group_kill"), nullptr);
    EXPECT_EQ(memory.at("swap").at("events").at("fail"), nullptr);
    EXPECT_EQ(memory.at("psi").at("some").at("avg10_centipercent"), "125");
    EXPECT_EQ(memory.at("psi").at("some").at("total_microseconds"), "99");
    ASSERT_EQ(memory.at("not_exposed_metrics"),
              Json::array({"memory.events_local.oom_group_kill"}));
    ASSERT_EQ(memory.at("unavailable_sources").size(), 1U);
    EXPECT_EQ(memory.at("unavailable_sources").front().at("source"), "memory.swap.events");
    EXPECT_EQ(memory.at("unavailable_sources").front().at("code"), "not_found");
    EXPECT_EQ(memory.at("unavailable_sources").front().at("detail"),
              "The source file was not found.");
}

TEST(SchemaV2Serializer, RejectsAContradictorySessionEnd) {
    const auto serialized = serialize_schema_v2_session_end(
        SamplingSessionOutcome::interrupted, 0U, std::chrono::system_clock::time_point{},
        SamplingSessionFailure{.code = SamplingSessionFailureCode::output_write_failed,
                               .detail = "This must not accompany an interrupted outcome."});

    ASSERT_FALSE(serialized.has_value());
    EXPECT_EQ(serialized.error().code, SamplingJsonlSerializationErrorCode::invalid_session_end);
}

} // namespace
} // namespace memoptima::sampling::detail

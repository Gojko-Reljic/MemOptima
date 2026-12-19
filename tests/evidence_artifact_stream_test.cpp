#include "linux/cgroup_v2/docker_container_scanner_impl.hpp"
#include <memoptima/evidence/evidence_artifact_stream.hpp>
#include <memoptima/sampling/evidence_models.hpp>
#include <memoptima/sampling/jsonl_serializer.hpp>
#include <memoptima/sampling/sampling_configuration.hpp>
#include <memoptima/sampling/session_runner.hpp>

#include "evidence_artifact_reader.hpp"
#include "sampling/schema_v2_serializer.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

namespace memoptima::evidence {
namespace {

class EvidenceArtifactStreamTest : public testing::Test {
  protected:
    void SetUp() override {
        directory_ = std::filesystem::temp_directory_path() /
                     ("memoptima-evidence-stream-" + std::to_string(::getpid()) + "-" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(std::filesystem::create_directory(directory_));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
        EXPECT_FALSE(error) << error.message();
    }

    std::filesystem::path write_artifact() const {
        const auto count = sampling::SamplingCount::create(1U);
        const auto interval = sampling::SamplingInterval::create(std::chrono::seconds{10});
        EXPECT_TRUE(count.has_value());
        EXPECT_TRUE(interval.has_value());

        const auto path = directory_ / "sample.jsonl";
        std::ofstream output{path};
        EXPECT_TRUE(output.is_open());
        output << *sampling::serialize_session_start(*count, *interval,
                                                     std::chrono::system_clock::time_point{})
               << '\n';
        output
            << R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"1970-01-01T00:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","cgroup_path":"/docker/example","memory":{"current_bytes":"100","high_bytes":"max","max_bytes":"400","events":{"high":"0","max":"0","oom":"0","oom_kill":"0"},"stat":{"anonymous_bytes":"0","file_backed_bytes":"0"},"swap_current_bytes":"0","psi":{"some":null,"full":null},"unavailable_metrics":[]},"assessment":{"overall_risk":"low","coverage":"complete","findings":[],"unavailable_evidence":[]}}]})"
            << '\n';
        output << *sampling::serialize_session_end(sampling::SamplingSessionOutcome::completed, 1U,
                                                   std::chrono::system_clock::time_point{} +
                                                       std::chrono::seconds{10},
                                                   std::nullopt)
               << '\n';
        return path;
    }

    std::filesystem::path write_malformed_artifact() const {
        const auto count = sampling::SamplingCount::create(1U);
        const auto interval = sampling::SamplingInterval::create(std::chrono::seconds{10});
        EXPECT_TRUE(count.has_value());
        EXPECT_TRUE(interval.has_value());

        const auto path = directory_ / "malformed.jsonl";
        std::ofstream output{path};
        EXPECT_TRUE(output.is_open());
        output << *sampling::serialize_session_start(*count, *interval,
                                                     std::chrono::system_clock::time_point{})
               << '\n';
        output << "not JSON\n";
        return path;
    }

    std::string session_start_record(std::uint32_t requested_sample_count) const {
        const auto count = sampling::SamplingCount::create(requested_sample_count);
        const auto interval = sampling::SamplingInterval::create(std::chrono::seconds{10});
        EXPECT_TRUE(count.has_value());
        EXPECT_TRUE(interval.has_value());
        return *sampling::serialize_session_start(*count, *interval,
                                                  std::chrono::system_clock::time_point{});
    }

    std::string sample_record(std::uint32_t sequence) const {
        const auto count = sampling::SamplingCount::create(sequence);
        EXPECT_TRUE(count.has_value());
        const sampling::SamplingEvidenceSample sample = sampling::SamplingEvidenceSample::create(
            *count, std::chrono::milliseconds{0}, std::chrono::system_clock::time_point{},
            std::chrono::milliseconds{0}, {}, 0U, {});
        return *sampling::serialize_sample(sample);
    }

    std::string session_end_record(std::uint32_t completed_sample_count,
                                   sampling::SamplingSessionOutcome outcome =
                                       sampling::SamplingSessionOutcome::completed) const {
        std::optional<sampling::SamplingSessionFailure> failure;
        if (outcome == sampling::SamplingSessionOutcome::failed) {
            failure = sampling::SamplingSessionFailure{
                .code = sampling::SamplingSessionFailureCode::output_write_failed,
                .detail = "The output could not be written.",
            };
        }
        return *sampling::serialize_session_end(outcome, completed_sample_count,
                                                std::chrono::system_clock::time_point{}, failure);
    }

    std::filesystem::path write_records(const std::string &name,
                                        const std::vector<std::string> &records) const {
        const auto path = directory_ / name;
        std::ofstream output{path};
        EXPECT_TRUE(output.is_open());
        for (const auto &record : records) {
            output << record << '\n';
        }
        return path;
    }

    std::filesystem::path directory_;
};

class CurrentPathGuard final {
  public:
    CurrentPathGuard() : original_{std::filesystem::current_path()} {}
    ~CurrentPathGuard() { std::filesystem::current_path(original_); }

    CurrentPathGuard(const CurrentPathGuard &) = delete;
    CurrentPathGuard &operator=(const CurrentPathGuard &) = delete;

  private:
    std::filesystem::path original_;
};

class CapturingSink final : public ArtifactSink {
  public:
    bool allow_v2{};
    bool accepts_schema_v2() const noexcept override { return allow_v2; }
    std::expected<void, ArtifactTraversalError>
    consume(const ArtifactSessionStart &start) override {
        starts.push_back(start);
        return {};
    }

    std::expected<void, ArtifactTraversalError> consume(const ArtifactSample &sample) override {
        samples.push_back(sample);
        return {};
    }

    std::expected<void, ArtifactTraversalError> consume(const ArtifactSessionEnd &end) override {
        ends.push_back(end);
        return {};
    }

    std::vector<ArtifactSessionStart> starts;
    std::vector<ArtifactSample> samples;
    std::vector<ArtifactSessionEnd> ends;
};

using Metric = artifact::ArtifactMemoryMetric;

std::vector<std::string> v2_records() {
    const auto count = sampling::SamplingCount::create(1U).value();
    const auto interval = sampling::SamplingInterval::create(std::chrono::seconds{10}).value();
    sampling::detail::SchemaV2MemoryModel memory{};
    memory.signals[static_cast<std::size_t>(Metric::high_bytes)] =
        artifact::ArtifactFiniteOrUnlimitedMemoryLimit{
            artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::unlimited};
    memory.signals[static_cast<std::size_t>(Metric::psi_some)] =
        ArtifactPsiMeasurement{10000, 0, 45, 99};
    memory.signals[static_cast<std::size_t>(Metric::psi_full)] =
        ArtifactMemoryMetricNotExposed{Metric::psi_full};
    memory.not_exposed_metrics = {Metric::psi_full};
    const auto source = artifact::ArtifactMemorySource::memory_swap_events;
    for (auto metric :
         {Metric::swap_events_high, Metric::swap_events_max, Metric::swap_events_fail})
        memory.signals[static_cast<std::size_t>(metric)] = ArtifactMemoryMetricUnavailable{source};
    memory.unavailable_sources = {
        {source, artifact::ArtifactUnavailableSourceCode::read_failed, {}}};
    const sampling::detail::SchemaV2SampleRecord sample{
        .sequence = count,
        .planned_offset = {},
        .captured_at = {},
        .schedule_delay = {},
        .containers = {{.container_id = DockerContainerId::parse(std::string(64, 'A')).value(),
                        .cgroup_path = "/docker/test",
                        .memory = memory}},
        .invalid_container_id_entry_count = 2,
        .container_limit_omitted_entry_count = 3,
        .discovery_warnings = {}};
    return {sampling::detail::serialize_schema_v2_session_start(count, interval, {}).value(),
            sampling::detail::serialize_schema_v2_sample(sample).value(),
            sampling::detail::serialize_schema_v2_session_end(
                sampling::SamplingSessionOutcome::completed, 1, {}, std::nullopt)
                .value()};
}

TEST_F(EvidenceArtifactStreamTest, ReplaysProductionV2SamplingWithPartialCgroupData) {
    const auto root = directory_ / "cgroups";
    const auto path = root / "docker" / std::string(64, 'a');
    ASSERT_TRUE(std::filesystem::create_directories(path));
    ASSERT_TRUE(std::filesystem::create_directory(root / "docker" / "invalid"));
    std::ofstream{path / "memory.current"} << "1234\n";
    std::ofstream{path / "memory.max"} << "max\n";
    std::ofstream{path / "memory.events.local"} << "oom 7\n";
    std::ofstream{path / "memory.stat"} << "anon broken\n";
    const auto artifact_path = directory_ / "v2-session.jsonl";
    const sampling::SamplingSessionConfiguration configuration{
        sampling::SamplingCount::create(1).value(),
        sampling::SamplingInterval::create(std::chrono::seconds{1}).value(), artifact_path};
    const sampling::SamplingSessionDependenciesV2 dependencies{
        .preflight = [] { return std::expected<void, std::string>{}; },
        .scan_containers =
            [&] { return linux::detail::scan_rootful_docker_containers_v2_from_root(root); },
        .current_utc_time = [] { return std::chrono::system_clock::time_point{}; },
        .current_steady_time = [] { return std::chrono::steady_clock::time_point{}; },
        .sleep_for = [](std::chrono::milliseconds) {},
        .stop_requested = [] { return false; }};
    const auto result = sampling::run_sampling_session_v2(configuration, dependencies);
    ASSERT_TRUE(result.has_value()) << result.error().detail;
    EXPECT_EQ(result->outcome, sampling::SamplingSessionOutcome::completed);
    CapturingSink sink;
    sink.allow_v2 = true;
    const auto replay = traverse_artifact(artifact_path, sink);
    ASSERT_TRUE(replay.has_value()) << replay.error().detail;
    EXPECT_FALSE(replay->incomplete);
    ASSERT_EQ(sink.samples.size(), 1U);
    const auto &sample = sink.samples.front();
    EXPECT_EQ(sample.invalid_container_id_entry_count, 1U);
    EXPECT_EQ(sample.container_limit_omitted_entry_count, 0U);
    EXPECT_EQ(sample.discovery_warning_count, 1U);
    ASSERT_EQ(sample.containers.size(), 1U);
    const auto &container = sample.containers.front();
    EXPECT_EQ(container.identity.cgroup_path, path.string());
    EXPECT_EQ(container.current_memory_bytes, 1234U);
    EXPECT_EQ(container.maximum_memory.kind, ArtifactMemoryLimitKind::unlimited);
    ASSERT_TRUE(container.schema_v2_memory.has_value());
    const auto &signals = container.schema_v2_memory->signals;
    EXPECT_EQ(std::get<std::uint64_t>(std::get<ArtifactSchemaV2MemoryValue>(
                  signals.at(static_cast<std::size_t>(Metric::events_local_oom)))),
              7U);
    EXPECT_TRUE(std::holds_alternative<ArtifactMemoryMetricUnavailable>(
        signals.at(static_cast<std::size_t>(Metric::stat_anonymous_bytes))));
    EXPECT_TRUE(std::holds_alternative<ArtifactMemoryMetricNotExposed>(
        signals.at(static_cast<std::size_t>(Metric::min_bytes))));
}

TEST_F(EvidenceArtifactStreamTest, GoldenV2PreservesEverySignalAndSampleEncoding) {
    const std::filesystem::path path{MEMOPTIMA_V2_FIXTURE};
    CapturingSink sink;
    sink.allow_v2 = true;
    const auto result = traverse_artifact(path, sink);
    ASSERT_TRUE(result.has_value()) << result.error().detail;
    EXPECT_FALSE(result->incomplete);
    ASSERT_EQ(sink.samples.size(), 2U);
    std::ifstream input{path};
    std::string line;
    ASSERT_TRUE(std::getline(input, line));
    for (const auto &sample : sink.samples) {
        ASSERT_TRUE(std::getline(input, line));
        ASSERT_EQ(sample.containers.size(), 1U);
        const auto &container = sample.containers.front();
        ASSERT_TRUE(container.schema_v2_memory.has_value());
        const auto &memory = *container.schema_v2_memory;
        ASSERT_EQ(memory.signals.size(), 37U);
        for (std::size_t i = 0; i < memory.signals.size(); ++i) {
            SCOPED_TRACE(i);
            const auto metric = static_cast<Metric>(i);
            const auto &signal = memory.signals[i];
            if (sample.sequence == 2 && metric == Metric::psi_full) {
                EXPECT_EQ(std::get<ArtifactMemoryMetricNotExposed>(signal).metric, metric);
                continue;
            }
            if (sample.sequence == 2 && metric >= Metric::events_local_low &&
                metric <= Metric::events_local_oom_group_kill) {
                EXPECT_EQ(std::get<ArtifactMemoryMetricUnavailable>(signal).source,
                          artifact::ArtifactMemorySource::memory_events_local);
                continue;
            }
            const auto &value = std::get<ArtifactSchemaV2MemoryValue>(signal);
            if (metric == Metric::psi_some || metric == Metric::psi_full) {
                const auto &psi = std::get<ArtifactPsiMeasurement>(value);
                EXPECT_EQ(psi.total_microseconds, metric == Metric::psi_some ? 39U : 43U);
            } else if (artifact::artifact_memory_metric_accepts_unlimited(metric)) {
                const auto &limit = std::get<artifact::ArtifactFiniteOrUnlimitedMemoryLimit>(value);
                using Kind = artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind;
                EXPECT_EQ(limit.kind,
                          metric == Metric::high_bytes ? Kind::unlimited : Kind::finite);
                if (metric != Metric::high_bytes) {
                    EXPECT_EQ(limit.bytes, i + 1U);
                }
            } else {
                EXPECT_EQ(std::get<std::uint64_t>(value), i + 1U);
            }
        }
        ASSERT_TRUE(sample.invalid_container_id_entry_count.has_value());
        ASSERT_TRUE(sample.container_limit_omitted_entry_count.has_value());
        const sampling::detail::SchemaV2SampleRecord record{
            .sequence = sampling::SamplingCount::create(sample.sequence).value(),
            .planned_offset = sample.captured_at - sink.starts.at(0).started_at,
            .captured_at = sample.captured_at,
            .schedule_delay = {},
            .containers = {{.container_id =
                                DockerContainerId::parse(container.identity.container_id).value(),
                            .cgroup_path = container.identity.cgroup_path,
                            .memory = {memory.signals, memory.not_exposed_metrics,
                                       memory.unavailable_sources}}},
            .invalid_container_id_entry_count = sample.invalid_container_id_entry_count.value(),
            .container_limit_omitted_entry_count =
                sample.container_limit_omitted_entry_count.value(),
            .discovery_warnings = {}};
        EXPECT_EQ(sampling::detail::serialize_schema_v2_sample(record).value(), line);
    }
}

TEST_F(EvidenceArtifactStreamTest, OptedInReaderKeepsVersionOneProjection) {
    CapturingSink sink;
    sink.allow_v2 = true;
    ASSERT_TRUE(traverse_artifact(write_artifact(), sink).has_value());
    const auto &sample = sink.samples.at(0);
    EXPECT_FALSE(sample.invalid_container_id_entry_count.has_value());
    EXPECT_FALSE(sample.container_limit_omitted_entry_count.has_value());
    EXPECT_FALSE(sample.containers.at(0).schema_v2_memory.has_value());
    EXPECT_EQ(sample.containers.at(0).current_memory_bytes, 100U);
}

TEST_F(EvidenceArtifactStreamTest, SchemaV2RequiresOptInBeforeAnyCallback) {
    const auto records = v2_records();
    const auto path = write_records("v2.jsonl", records);
    for (bool beneath : {false, true}) {
        CapturingSink sink;
        const auto result = beneath ? traverse_artifact_beneath(directory_, path.filename(), sink)
                                    : traverse_artifact(path, sink);
        ASSERT_FALSE(result);
        EXPECT_TRUE(sink.starts.empty() && sink.samples.empty() && sink.ends.empty());
        EXPECT_EQ(result.error().detail,
                  "Line 1 at $.schema_version [unsupported_schema_version]: Only schema_version 1 "
                  "is supported.\nLine 2 at $.schema_version [unsupported_schema_version]: Only "
                  "schema_version 1 is supported.\nLine 3 at $.schema_version "
                  "[unsupported_schema_version]: Only schema_version 1 is supported.");
        sink.allow_v2 = true;
        const auto accepted = beneath ? traverse_artifact_beneath(directory_, path.filename(), sink)
                                      : traverse_artifact(path, sink);
        ASSERT_TRUE(accepted.has_value()) << accepted.error().detail;
        EXPECT_FALSE(accepted->incomplete);
        ASSERT_EQ(sink.starts.size(), 1U);
        ASSERT_EQ(sink.ends.size(), 1U);
        ASSERT_EQ(sink.samples.size(), 1U);
        const auto &sample = sink.samples.front();
        EXPECT_EQ(sample.skipped_container_count, 5U);
        EXPECT_EQ(sample.invalid_container_id_entry_count, 2U);
        EXPECT_EQ(sample.container_limit_omitted_entry_count, 3U);
        ASSERT_EQ(sample.containers.size(), 1U);
        const auto &observation = sample.containers.front();
        EXPECT_EQ(observation.high_memory.kind, ArtifactMemoryLimitKind::unlimited);
        ASSERT_TRUE(observation.schema_v2_memory);
        const auto &memory = *observation.schema_v2_memory;
        const auto signal = [&](Metric metric) -> const auto & {
            return memory.signals.at(static_cast<std::size_t>(metric));
        };
        EXPECT_EQ(std::get<ArtifactPsiMeasurement>(
                      std::get<ArtifactSchemaV2MemoryValue>(signal(Metric::psi_some)))
                      .average_10_centipercent,
                  10000U);
        EXPECT_EQ(std::get<ArtifactMemoryMetricNotExposed>(signal(Metric::psi_full)).metric,
                  Metric::psi_full);
        EXPECT_EQ(
            std::get<ArtifactMemoryMetricUnavailable>(signal(Metric::swap_events_fail)).source,
            artifact::ArtifactMemorySource::memory_swap_events);
        EXPECT_EQ(std::get<artifact::ArtifactFiniteOrUnlimitedMemoryLimit>(
                      std::get<ArtifactSchemaV2MemoryValue>(signal(Metric::low_bytes)))
                      .kind,
                  artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::finite);
    }
}

TEST_F(EvidenceArtifactStreamTest, SchemaV2RejectsInvalidSignalsBeforeSampleDelivery) {
    auto records = v2_records();
    using Json = nlohmann::json;
    const auto valid = Json::parse(records[1]);
    const auto reject = [&](const auto &mutate) {
        auto sample = valid;
        mutate(sample, sample["containers"][0]["memory"]);
        records[1] = sample.dump();
        CapturingSink sink;
        sink.allow_v2 = true;
        const auto result = traverse_artifact(write_records("bad.jsonl", records), sink);
        ASSERT_FALSE(result);
        EXPECT_EQ(sink.starts.size(), 1U);
        EXPECT_TRUE(sink.samples.empty() && sink.ends.empty());
        EXPECT_TRUE(result.error().detail.starts_with("Line 2 "));
    };
    reject([](Json &s, Json &) { s["invalid_container_id_entry_count"] = "18446744073709551615"; });
    reject([](Json &s, Json &) { s["skipped_container_count"] = "1"; });
    reject([](Json &s, Json &) { s["containers"][0]["assessment"] = {}; });
    reject([](Json &, Json &m) { m["current_bytes"] = "max"; });
    reject([](Json &, Json &m) { m["peak_bytes"] = "01"; });
    reject([](Json &, Json &m) { m["events"]["high"] = nullptr; });
    reject([](Json &, Json &m) { m["events_local"]["extra"] = "0"; });
    reject([](Json &, Json &m) { m["psi"]["some"]["avg10_centipercent"] = "10001"; });
    reject([](Json &, Json &m) { m["psi"]["some"].erase("total_microseconds"); });
    reject([](Json &, Json &m) { m["swap"]["events"]["fail"] = "1"; });
    reject([](Json &, Json &m) { m["psi"]["some"]["avg60_centipercent"] = 100; });
    reject(
        [](Json &, Json &m) { m["psi"]["some"]["total_microseconds"] = "18446744073709551616"; });
    reject([](Json &, Json &m) { m["unavailable_sources"][0]["code"] = "unknown"; });
    reject([](Json &, Json &m) { m["unavailable_sources"][0]["source"] = "memory.unknown"; });
    reject([](Json &, Json &m) {
        const auto duplicate = m["unavailable_sources"][0];
        m["unavailable_sources"].push_back(duplicate);
    });
    reject([](Json &, Json &m) { m["psi"]["full"] = m["psi"]["some"]; });
    reject([](Json &, Json &m) { m["unavailable_sources"][0]["detail"] = "wrong"; });
    reject([](Json &, Json &m) {
        m["not_exposed_metrics"] = {"memory.swap.events.fail", "memory.psi.full"};
    });
    reject([](Json &, Json &m) { m["not_exposed_metrics"].push_back("memory.psi.full"); });
    reject([](Json &, Json &m) {
        m["low_bytes"] = nullptr;
        m["not_exposed_metrics"].push_back("memory.low_bytes");
    });
}

TEST_F(EvidenceArtifactStreamTest, RejectsMixedSchemaVersions) {
    auto records = v2_records();
    for (std::size_t i = 0; i < 3; ++i) {
        auto mixed = records;
        mixed[i] = std::array{session_start_record(1), sample_record(1), session_end_record(1)}[i];
        CapturingSink sink;
        sink.allow_v2 = true;
        const auto result = traverse_artifact(write_records("mixed.jsonl", mixed), sink);
        ASSERT_FALSE(result);
        EXPECT_NE(result.error().detail.find("schema version changed"), std::string::npos);
        EXPECT_TRUE(sink.ends.empty());
    }
}

class DiscardingRecordSink final : public detail::EvidenceArtifactRecordSink {
  public:
    std::expected<void, detail::EvidenceArtifactTraversalError>
    consume(const detail::EvidenceArtifactRecord &) override {
        return {};
    }
};

class FailingAfterFirstRecordSink final : public detail::EvidenceArtifactRecordSink {
  public:
    std::expected<void, detail::EvidenceArtifactTraversalError>
    consume(const detail::EvidenceArtifactRecord &) override {
        ++consume_count;
        if (consume_count > 1U) {
            return std::unexpected(
                detail::EvidenceArtifactTraversalError{.detail = "The sink rejected this record."});
        }
        return {};
    }

    std::size_t consume_count{};
};

TEST_F(EvidenceArtifactStreamTest, StreamsValidatedEvidenceThroughThePublicContract) {
    (void)write_artifact();
    CapturingSink sink;

    const auto traversal = traverse_artifact_beneath(directory_, "sample.jsonl", sink);

    ASSERT_TRUE(traversal.has_value()) << traversal.error().detail;
    EXPECT_FALSE(traversal->incomplete);
    ASSERT_EQ(sink.starts.size(), 1U);
    EXPECT_EQ(sink.starts[0].started_at_utc, "1970-01-01T00:00:00.000Z");
    EXPECT_FALSE(sink.starts[0].application_version.empty());
    EXPECT_EQ(sink.starts[0].requested_interval_ms, 10'000U);
    ASSERT_EQ(sink.samples.size(), 1U);
    EXPECT_EQ(sink.samples[0].sequence, 1U);
    EXPECT_EQ(sink.samples[0].captured_at_utc, "1970-01-01T00:00:00.000Z");
    EXPECT_EQ(sink.samples[0].skipped_container_count, 0U);
    EXPECT_EQ(sink.samples[0].discovery_warning_count, 0U);
    ASSERT_EQ(sink.samples[0].containers.size(), 1U);
    const auto &container = sink.samples[0].containers[0];
    EXPECT_EQ(container.identity.container_id,
              "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    EXPECT_EQ(container.identity.cgroup_path, "/docker/example");
    EXPECT_EQ(container.current_memory_bytes, 100U);
    EXPECT_EQ(container.high_memory.kind, ArtifactMemoryLimitKind::unlimited);
    EXPECT_EQ(container.maximum_memory.kind, ArtifactMemoryLimitKind::finite);
    EXPECT_EQ(container.maximum_memory.bytes, 400U);
    EXPECT_EQ(container.high_events, 0U);
    EXPECT_EQ(container.max_events, 0U);
    EXPECT_EQ(container.oom_events, 0U);
    EXPECT_EQ(container.oom_kills, 0U);
    ASSERT_EQ(sink.ends.size(), 1U);
    EXPECT_EQ(sink.ends[0].outcome, ArtifactSessionOutcome::completed);
}

TEST_F(EvidenceArtifactStreamTest, StreamsTheLargestValidRequestedInterval) {
    std::string start = session_start_record(1U);
    constexpr std::string_view old_interval{"\"requested_interval_ms\":\"10000\""};
    const auto position = start.find(old_interval);
    ASSERT_NE(position, std::string::npos);
    start.replace(position, old_interval.size(),
                  "\"requested_interval_ms\":\"18446744073709551615\"");
    const auto path = write_records("maximum-interval.jsonl", {
                                                                  start,
                                                                  sample_record(1U),
                                                                  session_end_record(1U),
                                                              });
    CapturingSink sink;

    const auto traversal = traverse_artifact(path, sink);

    ASSERT_TRUE(traversal.has_value()) << traversal.error().detail;
    ASSERT_EQ(sink.starts.size(), 1U);
    EXPECT_EQ(sink.starts[0].requested_interval_ms, std::numeric_limits<std::uint64_t>::max());
}

TEST_F(EvidenceArtifactStreamTest, ProjectsSampleSequenceAndScanSummary) {
    std::string sample = sample_record(1U);
    constexpr std::string_view empty_scan_summary{
        "\"skipped_container_count\":\"0\",\"discovery_warnings\":[]"};
    const auto position = sample.find(empty_scan_summary);
    ASSERT_NE(position, std::string::npos);
    sample.replace(position, empty_scan_summary.size(),
                   "\"skipped_container_count\":\"7\",\"discovery_warnings\":[{\"code\":\"test\","
                   "\"cgroup_path\":\"/docker\",\"detail\":\"test warning\"}]");
    const auto path = write_records("scan-summary.jsonl", {
                                                              session_start_record(1U),
                                                              sample,
                                                              session_end_record(1U),
                                                          });
    CapturingSink sink;

    const auto traversal = traverse_artifact(path, sink);

    ASSERT_TRUE(traversal.has_value()) << traversal.error().detail;
    ASSERT_EQ(sink.samples.size(), 1U);
    EXPECT_EQ(sink.samples[0].sequence, 1U);
    EXPECT_EQ(sink.samples[0].skipped_container_count, 7U);
    EXPECT_EQ(sink.samples[0].discovery_warning_count, 1U);
}

TEST_F(EvidenceArtifactStreamTest, ProjectsEveryTerminalOutcome) {
    const std::array outcomes{
        std::pair{sampling::SamplingSessionOutcome::completed, ArtifactSessionOutcome::completed},
        std::pair{sampling::SamplingSessionOutcome::interrupted,
                  ArtifactSessionOutcome::interrupted},
        std::pair{sampling::SamplingSessionOutcome::failed, ArtifactSessionOutcome::failed},
    };
    for (const auto &[input, expected] : outcomes) {
        const auto path = write_records(
            "terminal-" + std::to_string(static_cast<int>(input)) + ".jsonl",
            {session_start_record(1U), sample_record(1U), session_end_record(1U, input)});
        CapturingSink sink;

        const auto traversal = traverse_artifact(path, sink);

        ASSERT_TRUE(traversal.has_value()) << traversal.error().detail;
        ASSERT_EQ(sink.ends.size(), 1U);
        EXPECT_EQ(sink.ends[0].outcome, expected);
    }
}

TEST_F(EvidenceArtifactStreamTest, CanonicalizesDockerIdentifierBeforePublishingIdentity) {
    const auto artifact = write_artifact();
    std::ifstream input{artifact};
    ASSERT_TRUE(input.is_open());
    std::string contents{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    constexpr std::string_view lowercase_id{
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    constexpr std::string_view mixed_case_id{
        "AaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAa"};
    const auto position = contents.find(lowercase_id);
    ASSERT_NE(position, std::string::npos);
    contents.replace(position, lowercase_id.size(), mixed_case_id);
    std::ofstream output{artifact, std::ios::trunc};
    ASSERT_TRUE(output.is_open());
    output << contents;
    output.close();

    CapturingSink sink;
    const auto traversal = traverse_artifact(artifact, sink);

    ASSERT_TRUE(traversal.has_value()) << traversal.error().detail;
    ASSERT_EQ(sink.samples.size(), 1U);
    ASSERT_EQ(sink.samples[0].containers.size(), 1U);
    EXPECT_EQ(sink.samples[0].containers[0].identity.container_id, lowercase_id);
}

TEST_F(EvidenceArtifactStreamTest, PreservesUserPathSemanticsForBareAndSymlinkDirectoryPaths) {
    const auto artifact = write_artifact();
    const auto linked_directory = directory_ / "linked-directory";
    std::error_code symlink_error;
    std::filesystem::create_directory_symlink(directory_, linked_directory, symlink_error);
    ASSERT_FALSE(symlink_error) << symlink_error.message();

    CapturingSink symlink_sink;
    const auto through_symlink =
        traverse_artifact(linked_directory / artifact.filename(), symlink_sink);
    ASSERT_TRUE(through_symlink.has_value()) << through_symlink.error().detail;
    ASSERT_EQ(symlink_sink.samples.size(), 1U);

    CurrentPathGuard guard;
    std::filesystem::current_path(directory_);
    CapturingSink bare_name_sink;
    const auto bare_name = traverse_artifact(artifact.filename(), bare_name_sink);
    ASSERT_TRUE(bare_name.has_value()) << bare_name.error().detail;
    ASSERT_EQ(bare_name_sink.samples.size(), 1U);
}

TEST_F(EvidenceArtifactStreamTest, DeliversProvisionalEventsBeforeALaterValidationFailure) {
    (void)write_malformed_artifact();
    CapturingSink sink;

    const auto traversal = traverse_artifact_beneath(directory_, "malformed.jsonl", sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_FALSE(traversal.error().detail.empty());
    ASSERT_EQ(sink.starts.size(), 1U);
    EXPECT_TRUE(sink.samples.empty());
    EXPECT_TRUE(sink.ends.empty());
}

TEST_F(EvidenceArtifactStreamTest, PreservesValidationErrorsBeforeRecordOrderErrors) {
    const auto path = directory_ / "duplicate-start.jsonl";
    std::ofstream output{path};
    ASSERT_TRUE(output.is_open());
    output
        << R"({"record_type":"session_start","schema_version":1,"application_version":"0.10.0","started_at_utc":"2026-11-26T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
        << '\n';
    output << '\n';
    output << R"({"record_type":"sample","record_type":"sample"})" << '\n';
    output
        << R"({"record_type":"session_start","schema_version":1,"application_version":"0.10.0","started_at_utc":"2026-11-26T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})"
        << '\n';
    output.close();

    DiscardingRecordSink sink;
    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 3 at $.record_type [duplicate_key]"),
              std::string::npos);
    EXPECT_EQ(traversal.error().detail.find("invalid record order"), std::string::npos);
}

TEST_F(EvidenceArtifactStreamTest, RejectsNonContiguousSampleSequences) {
    const auto path = write_records("non-contiguous.jsonl", {
                                                                session_start_record(2U),
                                                                sample_record(1U),
                                                                sample_record(3U),
                                                            });
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().detail, "Line 3: sample sequences must be contiguous.");
}

TEST_F(EvidenceArtifactStreamTest, RejectsSampleCountAboveRequestedContract) {
    const auto path = write_records("too-many-samples.jsonl", {
                                                                  session_start_record(1U),
                                                                  sample_record(1U),
                                                                  sample_record(2U),
                                                              });
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().detail,
              "Line 3: sample count exceeds the requested sampling contract.");
}

TEST_F(EvidenceArtifactStreamTest, RejectsTerminalSampleCountThatDoesNotMatchRecords) {
    const auto path = write_records("terminal-count-mismatch.jsonl", {
                                                                         session_start_record(1U),
                                                                         sample_record(1U),
                                                                         session_end_record(0U),
                                                                     });
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().detail,
              "Line 3: terminal sample count does not match the records.");
}

TEST_F(EvidenceArtifactStreamTest, RejectsArtifactWithoutSessionStart) {
    const auto path = write_records("missing-start.jsonl", {});
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().detail, "The artifact has no session_start record.");
}

TEST_F(EvidenceArtifactStreamTest, ValidatesOnlyAfterAnInvalidSample) {
    const auto path = write_records("validation-only.jsonl", {
                                                                 session_start_record(3U),
                                                                 sample_record(1U),
                                                                 "not JSON",
                                                                 sample_record(3U),
                                                                 session_end_record(3U),
                                                             });
    CapturingSink sink;

    const auto traversal = traverse_artifact_beneath(directory_, path.filename(), sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 3 at $ [invalid_json]"), std::string::npos);
    EXPECT_EQ(traversal.error().detail.find("sample sequences must be contiguous"),
              std::string::npos);
    EXPECT_EQ(sink.starts.size(), 1U);
    EXPECT_EQ(sink.samples.size(), 1U);
    EXPECT_TRUE(sink.ends.empty());
}

TEST_F(EvidenceArtifactStreamTest, ReportsMultipleValidationFailuresAfterTheFirst) {
    const auto path =
        write_records("multiple-validation-failures.jsonl", {
                                                                session_start_record(2U),
                                                                "not JSON",
                                                                sample_record(1U),
                                                                "not JSON",
                                                            });
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 2 at $ [invalid_json]"), std::string::npos);
    EXPECT_NE(traversal.error().detail.find("Line 4 at $ [invalid_json]"), std::string::npos);
}

TEST_F(EvidenceArtifactStreamTest, ReturnsReaderFailureAfterValidationDiagnostics) {
    const auto path = write_records("validation-then-long-line.jsonl", {
                                                                           session_start_record(1U),
                                                                           "not JSON",
                                                                           std::string(1024U, 'x'),
                                                                       });
    auto input = EvidenceInputReader::open(path, 512U, 4096U);
    ASSERT_TRUE(input.has_value()) << input.error().detail;
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse(*input, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 2 at $ [invalid_json]"), std::string::npos);
    EXPECT_NE(traversal.error().detail.find("Reading stopped: A JSON Lines record exceeds the "
                                            "configured size limit."),
              std::string::npos);
}

TEST_F(EvidenceArtifactStreamTest, DoesNotDeliverRecordsToTheSinkAfterValidationFailure) {
    const auto path =
        write_records("validation-suppresses-sink.jsonl", {
                                                              session_start_record(1U),
                                                              "not JSON",
                                                              sample_record(1U),
                                                          });
    FailingAfterFirstRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 2 at $ [invalid_json]"), std::string::npos);
    EXPECT_EQ(traversal.error().detail.find("The sink rejected this record."), std::string::npos);
    EXPECT_EQ(sink.consume_count, 1U);
}

TEST_F(EvidenceArtifactStreamTest, StopsAfterTwentyValidationDiagnostics) {
    std::vector<std::string> records{session_start_record(25U)};
    for (std::size_t index{}; index < 25U; ++index) {
        records.push_back("not JSON");
    }
    const auto path = write_records("validation-diagnostic-limit.jsonl", records);
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 21 at $ [invalid_json]"), std::string::npos);
    EXPECT_EQ(traversal.error().detail.find("Line 22 at $ [invalid_json]"), std::string::npos);
    EXPECT_EQ(std::count(traversal.error().detail.begin(), traversal.error().detail.end(), '\n'),
              19);
}

TEST_F(EvidenceArtifactStreamTest, StopsImmediatelyAtALifecycleFailureBeforeValidation) {
    const auto path = write_records("lifecycle-before-validation.jsonl", {
                                                                             sample_record(1U),
                                                                             "not JSON",
                                                                         });
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().detail, "Line 1: invalid record order.");
}

TEST_F(EvidenceArtifactStreamTest, DoesNotEvaluateRecordOrderAfterAnInvalidSessionStart) {
    const auto path = write_records("invalid-start.jsonl", {
                                                               "not JSON",
                                                               session_start_record(1U),
                                                           });
    DiscardingRecordSink sink;

    const auto traversal = detail::traverse_evidence_artifact(path, sink);

    ASSERT_FALSE(traversal.has_value());
    EXPECT_NE(traversal.error().detail.find("Line 1 at $ [invalid_json]"), std::string::npos);
    EXPECT_EQ(traversal.error().detail.find("invalid record order"), std::string::npos);
}

} // namespace
} // namespace memoptima::evidence

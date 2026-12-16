#include "sampling/schema_v2_serializer.hpp"

#include <memoptima/application_info.hpp>
#include <memoptima/sampling/output_contract.hpp>
#include <memoptima/utc_timestamp.hpp>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <utility>

namespace memoptima::sampling::detail {
namespace {

using Json = nlohmann::ordered_json;

constexpr std::uint32_t kSchemaVersion = 2;

template <typename Enum> [[nodiscard]] constexpr std::size_t index(const Enum value) {
    return static_cast<std::size_t>(value);
}

[[nodiscard]] std::string decimal(const std::uint64_t value) { return std::to_string(value); }

[[nodiscard]] std::string warning_code_name(const DockerContainerScanWarningCode code) {
    switch (code) {
    case DockerContainerScanWarningCode::docker_cgroup_layout_not_found:
        return "docker_cgroup_layout_not_found";
    case DockerContainerScanWarningCode::cgroup_directory_open_failed:
        return "cgroup_directory_open_failed";
    case DockerContainerScanWarningCode::cgroup_directory_read_failed:
        return "cgroup_directory_read_failed";
    case DockerContainerScanWarningCode::invalid_container_identifier:
        return "invalid_container_identifier";
    case DockerContainerScanWarningCode::duplicate_container_identifier:
        return "duplicate_container_identifier";
    case DockerContainerScanWarningCode::discovery_warnings_truncated:
        return "discovery_warnings_truncated";
    }
    return "unknown";
}

[[nodiscard]] Json warning(const DockerContainerScanWarning &value) {
    return Json{{"code", warning_code_name(value.code)},
                {"cgroup_path", value.cgroup_path.string()},
                {"detail", value.detail}};
}

[[nodiscard]] std::string outcome_name(const SamplingSessionOutcome outcome) {
    switch (outcome) {
    case SamplingSessionOutcome::completed:
        return "completed";
    case SamplingSessionOutcome::interrupted:
        return "interrupted";
    case SamplingSessionOutcome::failed:
        return "failed";
    }
    return "unknown";
}

[[nodiscard]] std::string failure_code_name(const SamplingSessionFailureCode code) {
    switch (code) {
    case SamplingSessionFailureCode::output_size_limit_reached:
        return "output_size_limit_reached";
    case SamplingSessionFailureCode::output_write_failed:
        return "output_write_failed";
    case SamplingSessionFailureCode::output_flush_failed:
        return "output_flush_failed";
    }
    return "unknown";
}

template <typename BuildRecord>
[[nodiscard]] std::expected<std::string, SamplingJsonlSerializationError>
serialize_record(const std::chrono::system_clock::time_point timestamp, BuildRecord build_record) {
    const auto formatted_timestamp =
        format_utc_timestamp(timestamp, UtcTimestampPrecision::milliseconds);
    if (!formatted_timestamp.has_value()) {
        return std::unexpected(SamplingJsonlSerializationError{
            .code = SamplingJsonlSerializationErrorCode::timestamp_format_failed,
            .detail = formatted_timestamp.error().detail,
        });
    }
    try {
        return build_record(*formatted_timestamp)
            .dump(-1, ' ', false, Json::error_handler_t::replace);
    } catch (const std::exception &exception) {
        return std::unexpected(SamplingJsonlSerializationError{
            .code = SamplingJsonlSerializationErrorCode::json_serialization_failed,
            .detail = exception.what(),
        });
    }
}

[[nodiscard]] Json signal_value(const SchemaV2MemorySignal &signal) {
    if (const auto *value = std::get_if<SchemaV2MemoryValue>(&signal)) {
        if (const auto *bytes = std::get_if<std::uint64_t>(value))
            return decimal(*bytes);
        if (const auto *limit = std::get_if<artifact::ArtifactFiniteOrUnlimitedMemoryLimit>(value))
            return limit->kind == artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind::unlimited
                       ? Json(Json::string_t{"max"})
                       : Json(Json::string_t{decimal(limit->bytes)});
        const auto &psi = std::get<evidence::ArtifactPsiMeasurement>(*value);
        return Json{{"avg10_centipercent", decimal(psi.average_10_centipercent)},
                    {"avg60_centipercent", decimal(psi.average_60_centipercent)},
                    {"avg300_centipercent", decimal(psi.average_300_centipercent)},
                    {"total_microseconds", decimal(psi.total_microseconds)}};
    }
    return nullptr;
}

[[nodiscard]] const SchemaV2MemorySignal &signal(const SchemaV2MemoryModel &memory,
                                                 const artifact::ArtifactMemoryMetric metric) {
    return memory.signals[index(metric)];
}

[[nodiscard]] Json memory(const SchemaV2MemoryModel &value) {
    const auto metric = [&value](const artifact::ArtifactMemoryMetric item) {
        return signal_value(signal(value, item));
    };
    Json not_exposed = Json::array();
    for (const artifact::ArtifactMemoryMetric item : value.not_exposed_metrics)
        not_exposed.push_back(artifact::artifact_memory_metric_name(item));
    Json unavailable = Json::array();
    for (const evidence::ArtifactUnavailableSourceDiagnostic &item : value.unavailable_sources) {
        unavailable.push_back(
            Json{{"source", artifact::artifact_memory_source_name(item.source)},
                 {"code", artifact::artifact_unavailable_source_code_name(item.code)},
                 {"detail", artifact::artifact_unavailable_source_canonical_detail(item.code)}});
    }
    return Json{
        {"current_bytes", metric(artifact::ArtifactMemoryMetric::current_bytes)},
        {"min_bytes", metric(artifact::ArtifactMemoryMetric::min_bytes)},
        {"low_bytes", metric(artifact::ArtifactMemoryMetric::low_bytes)},
        {"high_bytes", metric(artifact::ArtifactMemoryMetric::high_bytes)},
        {"max_bytes", metric(artifact::ArtifactMemoryMetric::max_bytes)},
        {"peak_bytes", metric(artifact::ArtifactMemoryMetric::peak_bytes)},
        {"events",
         Json{{"low", metric(artifact::ArtifactMemoryMetric::events_low)},
              {"high", metric(artifact::ArtifactMemoryMetric::events_high)},
              {"max", metric(artifact::ArtifactMemoryMetric::events_max)},
              {"oom", metric(artifact::ArtifactMemoryMetric::events_oom)},
              {"oom_kill", metric(artifact::ArtifactMemoryMetric::events_oom_kill)},
              {"oom_group_kill", metric(artifact::ArtifactMemoryMetric::events_oom_group_kill)}}},
        {"events_local",
         Json{{"low", metric(artifact::ArtifactMemoryMetric::events_local_low)},
              {"high", metric(artifact::ArtifactMemoryMetric::events_local_high)},
              {"max", metric(artifact::ArtifactMemoryMetric::events_local_max)},
              {"oom", metric(artifact::ArtifactMemoryMetric::events_local_oom)},
              {"oom_kill", metric(artifact::ArtifactMemoryMetric::events_local_oom_kill)},
              {"oom_group_kill",
               metric(artifact::ArtifactMemoryMetric::events_local_oom_group_kill)}}},
        {"stat",
         Json{{"anonymous_bytes", metric(artifact::ArtifactMemoryMetric::stat_anonymous_bytes)},
              {"file_backed_bytes", metric(artifact::ArtifactMemoryMetric::stat_file_backed_bytes)},
              {"inactive_file_bytes",
               metric(artifact::ArtifactMemoryMetric::stat_inactive_file_bytes)},
              {"active_file_bytes", metric(artifact::ArtifactMemoryMetric::stat_active_file_bytes)},
              {"shmem_bytes", metric(artifact::ArtifactMemoryMetric::stat_shmem_bytes)},
              {"file_dirty_bytes", metric(artifact::ArtifactMemoryMetric::stat_file_dirty_bytes)},
              {"file_writeback_bytes",
               metric(artifact::ArtifactMemoryMetric::stat_file_writeback_bytes)},
              {"workingset_refault_anon",
               metric(artifact::ArtifactMemoryMetric::stat_workingset_refault_anon)},
              {"workingset_refault_file",
               metric(artifact::ArtifactMemoryMetric::stat_workingset_refault_file)},
              {"pgmajfault", metric(artifact::ArtifactMemoryMetric::stat_pgmajfault)}}},
        {"swap", Json{{"current_bytes", metric(artifact::ArtifactMemoryMetric::swap_current_bytes)},
                      {"high_bytes", metric(artifact::ArtifactMemoryMetric::swap_high_bytes)},
                      {"max_bytes", metric(artifact::ArtifactMemoryMetric::swap_max_bytes)},
                      {"peak_bytes", metric(artifact::ArtifactMemoryMetric::swap_peak_bytes)},
                      {"events",
                       Json{{"high", metric(artifact::ArtifactMemoryMetric::swap_events_high)},
                            {"max", metric(artifact::ArtifactMemoryMetric::swap_events_max)},
                            {"fail", metric(artifact::ArtifactMemoryMetric::swap_events_fail)}}}}},
        {"psi", Json{{"some", metric(artifact::ArtifactMemoryMetric::psi_some)},
                     {"full", metric(artifact::ArtifactMemoryMetric::psi_full)}}},
        {"not_exposed_metrics", std::move(not_exposed)},
        {"unavailable_sources", std::move(unavailable)}};
}

[[nodiscard]] Json container(const SchemaV2ContainerModel &value) {
    return Json{{"container_id", value.container_id.value()},
                {"cgroup_path", value.cgroup_path.string()},
                {"memory", memory(value.memory)}};
}

} // namespace

std::expected<std::string, SamplingJsonlSerializationError>
serialize_schema_v2_session_start(const SamplingCount requested_count,
                                  const SamplingInterval requested_interval,
                                  const std::chrono::system_clock::time_point started_at) {
    return serialize_record(
        started_at, [requested_count, requested_interval](const std::string &time) {
            return Json{{"record_type", "session_start"},
                        {"schema_version", kSchemaVersion},
                        {"application_version", version()},
                        {"started_at_utc", time},
                        {"requested_sample_count", requested_count.value()},
                        {"requested_interval_ms", decimal(requested_interval.value().count())},
                        {"output_max_bytes", decimal(kSamplingOutputMaximumBytes)},
                        {"output_permissions_octal", "0600"},
                        {"flush_after_each_record", true},
                        {"host_identifiers_included", false}};
        });
}

std::expected<std::string, SamplingJsonlSerializationError>
serialize_schema_v2_sample(const SchemaV2SampleRecord &sample) {
    return serialize_record(sample.captured_at, [&sample](const std::string &time) {
        Json warnings = Json::array();
        for (const DockerContainerScanWarning &item : sample.discovery_warnings)
            warnings.push_back(warning(item));
        Json containers = Json::array();
        for (const SchemaV2ContainerModel &item : sample.containers)
            containers.push_back(container(item));
        return Json{
            {"record_type", "sample"},
            {"schema_version", kSchemaVersion},
            {"sample_sequence", sample.sequence.value()},
            {"planned_offset_ms", decimal(sample.planned_offset.count())},
            {"captured_at_utc", time},
            {"schedule_delay_ms", decimal(sample.schedule_delay.count())},
            {"invalid_container_id_entry_count", decimal(sample.invalid_container_id_entry_count)},
            {"container_limit_omitted_entry_count",
             decimal(sample.container_limit_omitted_entry_count)},
            {"discovery_warnings", std::move(warnings)},
            {"containers", std::move(containers)}};
    });
}

std::expected<std::string, SamplingJsonlSerializationError>
serialize_schema_v2_session_end(const SamplingSessionOutcome outcome,
                                const std::uint32_t completed_sample_count,
                                const std::chrono::system_clock::time_point ended_at,
                                const std::optional<SamplingSessionFailure> &failure) {
    const bool failure_is_required = outcome == SamplingSessionOutcome::failed;
    if (failure_is_required != failure.has_value()) {
        return std::unexpected(SamplingJsonlSerializationError{
            .code = SamplingJsonlSerializationErrorCode::invalid_session_end,
            .detail =
                "A failed session requires failure details; other outcomes must not have them.",
        });
    }
    return serialize_record(
        ended_at, [outcome, completed_sample_count, &failure](const std::string &time) {
            Json failure_value = nullptr;
            if (failure.has_value())
                failure_value =
                    Json{{"code", failure_code_name(failure->code)}, {"detail", failure->detail}};
            return Json{{"record_type", "session_end"},
                        {"schema_version", kSchemaVersion},
                        {"outcome", outcome_name(outcome)},
                        {"completed_sample_count", completed_sample_count},
                        {"ended_at_utc", time},
                        {"failure", std::move(failure_value)}};
        });
}

} // namespace memoptima::sampling::detail

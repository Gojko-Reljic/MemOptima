#pragma once

#include <memoptima/sampling/jsonl_serializer.hpp>

#include "sampling/schema_v2_model.hpp"

#include <chrono>
#include <cstddef>
#include <expected>
#include <string>
#include <vector>

namespace memoptima::sampling::detail {

struct SchemaV2SampleRecord {
    SamplingCount sequence;
    std::chrono::milliseconds planned_offset;
    std::chrono::system_clock::time_point captured_at;
    std::chrono::milliseconds schedule_delay;
    std::vector<SchemaV2ContainerModel> containers;
    std::size_t invalid_container_id_entry_count{};
    std::size_t container_limit_omitted_entry_count{};
    std::vector<DockerContainerScanWarning> discovery_warnings;
};

// Each function returns one complete schema-v2 JSON object without its trailing JSON Lines newline.
// The production sampler remains on schema v1 until the v2 reader and typed adapter are available.
[[nodiscard]] std::expected<std::string, SamplingJsonlSerializationError>
serialize_schema_v2_session_start(SamplingCount requested_count,
                                  SamplingInterval requested_interval,
                                  std::chrono::system_clock::time_point started_at);

[[nodiscard]] std::expected<std::string, SamplingJsonlSerializationError>
serialize_schema_v2_sample(const SchemaV2SampleRecord &sample);

[[nodiscard]] std::expected<std::string, SamplingJsonlSerializationError>
serialize_schema_v2_session_end(SamplingSessionOutcome outcome,
                                std::uint32_t completed_sample_count,
                                std::chrono::system_clock::time_point ended_at,
                                const std::optional<SamplingSessionFailure> &failure);

} // namespace memoptima::sampling::detail

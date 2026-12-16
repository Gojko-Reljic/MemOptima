#include "sampling/schema_v2_serializer.hpp"

#include <memoptima/sampling/output_contract.hpp>

#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace memoptima::sampling::detail {
namespace {

using Json = nlohmann::json;

template <typename Enum> [[nodiscard]] constexpr std::size_t index(const Enum value) {
    return static_cast<std::size_t>(value);
}

[[nodiscard]] std::string container_id(const std::size_t number) {
    std::string value(64U, 'a');
    constexpr std::array digits{'0', '1', '2', '3', '4', '5', '6', '7',
                                '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::size_t remaining = number;
    for (std::size_t digit{}; digit < 4U; ++digit) {
        value[value.size() - 1U - digit] = digits[remaining & 0xFU];
        remaining >>= 4U;
    }
    return value;
}

[[nodiscard]] std::string bounded_path(const std::size_t number) {
    std::string path(365U, 'p');
    constexpr std::array digits{'0', '1', '2', '3', '4', '5', '6', '7',
                                '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::size_t remaining = number;
    for (std::size_t digit{}; digit < 4U; ++digit) {
        path[path.size() - 1U - digit] = digits[remaining & 0xFU];
        remaining >>= 4U;
    }
    return path;
}

[[nodiscard]] SchemaV2MemoryModel all_not_exposed_memory() {
    SchemaV2MemoryModel memory{};
    for (std::size_t metric{}; metric < linux::kCgroupMemoryV2MetricCount; ++metric) {
        const auto item = static_cast<artifact::ArtifactMemoryMetric>(metric);
        memory.signals[metric] = evidence::ArtifactMemoryMetricNotExposed{.metric = item};
        memory.not_exposed_metrics.push_back(item);
    }
    return memory;
}

[[nodiscard]] SchemaV2MemoryModel all_unavailable_memory() {
    SchemaV2MemoryModel memory{};
    for (std::size_t source{}; source < linux::kCgroupMemoryV2SourceCount; ++source) {
        const auto item = static_cast<artifact::ArtifactMemorySource>(source);
        memory.unavailable_sources.push_back(
            {.source = item,
             .code = artifact::ArtifactUnavailableSourceCode::numeric_overflow,
             .detail = std::string{artifact::artifact_unavailable_source_canonical_detail(
                 artifact::ArtifactUnavailableSourceCode::numeric_overflow)}});
    }
    for (std::size_t metric{}; metric < linux::kCgroupMemoryV2MetricCount; ++metric) {
        const auto item = static_cast<artifact::ArtifactMemoryMetric>(metric);
        const auto source = artifact::artifact_memory_metric_source(item);
        if (!source.has_value())
            std::terminate();
        memory.signals[metric] = evidence::ArtifactMemoryMetricUnavailable{.source = *source};
    }
    return memory;
}

[[nodiscard]] std::vector<DockerContainerScanWarning> maximum_warnings() {
    std::vector<DockerContainerScanWarning> warnings;
    warnings.reserve(kSamplingMaximumDiscoveryWarningsPerSample);
    for (std::size_t item{}; item < kSamplingMaximumDiscoveryWarningsPerSample; ++item) {
        std::string path(255U, '\x01');
        path.back() = static_cast<char>('a' + static_cast<char>(item % 26U));
        warnings.push_back({.code = DockerContainerScanWarningCode::invalid_container_identifier,
                            .cgroup_path = std::move(path),
                            .detail = "Ignoring a directory without a valid Docker container ID."});
    }
    return warnings;
}

[[nodiscard]] std::expected<SchemaV2SampleRecord, std::string>
maximum_record(const SchemaV2MemoryModel &memory) {
    const auto sequence = SamplingCount::create(1U);
    if (!sequence.has_value())
        return std::unexpected("Unable to construct the benchmark sample sequence.");
    std::vector<SchemaV2ContainerModel> containers;
    containers.reserve(kSamplingMaximumContainersPerSample);
    for (std::size_t item{}; item < kSamplingMaximumContainersPerSample; ++item) {
        const auto id = DockerContainerId::parse(container_id(item));
        if (!id.has_value())
            return std::unexpected("Unable to construct a benchmark Docker container ID.");
        containers.push_back(
            {.container_id = *id, .cgroup_path = bounded_path(item), .memory = memory});
    }
    return SchemaV2SampleRecord{
        .sequence = *sequence,
        .planned_offset = std::chrono::milliseconds{0},
        .captured_at = std::chrono::system_clock::time_point{},
        .schedule_delay = std::chrono::milliseconds{0},
        .containers = std::move(containers),
        .invalid_container_id_entry_count = 0U,
        .container_limit_omitted_entry_count = 0U,
        .discovery_warnings = maximum_warnings(),
    };
}

[[nodiscard]] std::size_t sax_nodes(const Json &value) {
    if (value.is_object()) {
        std::size_t nodes = 1U;
        for (const auto &[key, item] : value.items())
            nodes += 1U + sax_nodes(item);
        return nodes;
    }
    if (value.is_array()) {
        std::size_t nodes = 1U;
        for (const Json &item : value)
            nodes += sax_nodes(item);
        return nodes;
    }
    return 1U;
}

[[nodiscard]] bool report_shape(const char *const name, const SchemaV2MemoryModel &memory) {
    const auto record = maximum_record(memory);
    if (!record.has_value()) {
        std::cerr << name << ": " << record.error() << '\n';
        return false;
    }
    const auto serialized = serialize_schema_v2_sample(*record);
    if (!serialized.has_value()) {
        std::cerr << name << ": serialization failed: " << serialized.error().detail << '\n';
        return false;
    }
    const Json parsed = Json::parse(*serialized, nullptr, false);
    if (parsed.is_discarded()) {
        std::cerr << name << ": the serializer did not produce JSON.\n";
        return false;
    }
    const std::size_t nodes = sax_nodes(parsed);
    if (serialized->size() > kSamplingRecordMaximumBytes ||
        nodes > kSamplingMaximumJsonNodesPerRecord) {
        std::cerr << name << ": exceeded the schema-v2 record resource contract.\n";
        return false;
    }
    std::cout << name << "_serialized_bytes=" << serialized->size() << '\n';
    std::cout << name << "_sax_nodes=" << nodes << '\n';
    return true;
}

} // namespace

int run_schema_v2_record_resource_benchmark() {
    return report_shape("all_sources_unavailable", all_unavailable_memory()) &&
                   report_shape("all_not_exposed", all_not_exposed_memory())
               ? 0
               : 1;
}

} // namespace memoptima::sampling::detail

int main() {
    try {
        return memoptima::sampling::detail::run_schema_v2_record_resource_benchmark();
    } catch (const std::exception &exception) {
        std::cerr << "The schema-v2 resource benchmark failed: " << exception.what() << '\n';
        return 1;
    }
}

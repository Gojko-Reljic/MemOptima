#pragma once

#include <memoptima/artifact/schema_v2_vocabulary.hpp>
#include <memoptima/docker_container_memory_snapshot.hpp>
#include <memoptima/evidence/schema_v2.hpp>
#include <memoptima/linux/cgroup_memory_v2_collection.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace memoptima::sampling::detail {

using SchemaV2MemoryValue =
    std::variant<std::uint64_t, artifact::ArtifactFiniteOrUnlimitedMemoryLimit,
                 evidence::ArtifactPsiMeasurement>;
using SchemaV2MemorySignal = evidence::ArtifactMemorySignal<SchemaV2MemoryValue>;

// The diagnostic lists are derived from signals and source states in artifact enum order.
struct SchemaV2MemoryModel {
    std::array<SchemaV2MemorySignal, linux::kCgroupMemoryV2MetricCount> signals;
    std::vector<artifact::ArtifactMemoryMetric> not_exposed_metrics;
    std::vector<evidence::ArtifactUnavailableSourceDiagnostic> unavailable_sources;
};

// The scanner fills these counters when sample collection moves to schema v2. Keeping them in the
// private model now avoids changing the model shape when that migration happens.
struct SchemaV2SampleModel {
    std::size_t invalid_container_id_entry_count{};
    std::size_t container_limit_omitted_entry_count{};
};

// This is the private writer input for one schema-v2 container. It deliberately contains no
// schema-v1 assessment: schema-v2 records preserve collected source signals directly.
struct SchemaV2ContainerModel {
    DockerContainerId container_id;
    std::filesystem::path cgroup_path;
    SchemaV2MemoryModel memory;
};

enum class SchemaV2MemoryModelError : std::uint8_t {
    invalid_linux_collection,
};

[[nodiscard]] std::expected<SchemaV2MemoryModel, SchemaV2MemoryModelError>
map_cgroup_memory_v2_collection(const linux::CgroupMemoryV2Collection &collection);

[[nodiscard]] std::optional<artifact::ArtifactMemorySource>
map_cgroup_memory_v2_source(linux::CgroupMemoryV2Source source);
[[nodiscard]] std::optional<linux::CgroupMemoryV2Source>
map_artifact_memory_source(artifact::ArtifactMemorySource source);
[[nodiscard]] std::optional<artifact::ArtifactUnavailableSourceCode>
map_cgroup_memory_v2_unavailable_source_code(linux::CgroupMemoryV2UnavailableSourceCode code);
[[nodiscard]] std::optional<linux::CgroupMemoryV2UnavailableSourceCode>
map_artifact_unavailable_source_code(artifact::ArtifactUnavailableSourceCode code);
[[nodiscard]] std::optional<artifact::ArtifactMemoryMetric>
map_cgroup_memory_v2_metric(linux::CgroupMemoryV2Metric metric);
[[nodiscard]] std::optional<linux::CgroupMemoryV2Metric>
map_artifact_memory_metric(artifact::ArtifactMemoryMetric metric);

} // namespace memoptima::sampling::detail

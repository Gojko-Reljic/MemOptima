#include <memoptima/evidence_record_parser.hpp>
#include <memoptima/sampling/jsonl_serializer.hpp>
#include <memoptima/sampling/output_contract.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace memoptima::sampling {
namespace {

[[nodiscard]] CgroupMetricReadError
unavailable_with_path(std::string source, const std::string &path, std::string_view file_name) {
    return CgroupMetricReadError{
        .code = CgroupMetricReadErrorCode::file_open_failed,
        .source_name = std::move(source),
        .detail = "Unable to open " + path + "/" + std::string{file_name} + ".",
    };
}

[[nodiscard]] DockerContainerMemorySnapshot
maximal_unavailable_snapshot(DockerContainerId container_id, const std::string &path) {
    const auto unavailable = [&path](std::string source, std::string_view file_name) {
        return unavailable_with_path(std::move(source), path, file_name);
    };
    return {
        .container_id = std::move(container_id),
        .cgroup_path = path,
        .memory =
            {
                .current_memory = CgroupByteMetric{std::unexpected(
                    unavailable("memory.current", "memory.current"))},
                .limits =
                    CgroupMemoryLimits{
                        .high = CgroupMemoryLimitMetric{std::unexpected(
                            unavailable("memory.high", "memory.high"))},
                        .maximum = CgroupMemoryLimitMetric{std::unexpected(
                            unavailable("memory.max", "memory.max"))},
                    },
                .events =
                    CgroupMemoryEvents{
                        .high = CgroupEventMetric{std::unexpected(
                            unavailable("memory.events", "memory.events"))},
                        .maximum = CgroupEventMetric{std::unexpected(
                            unavailable("memory.events", "memory.events"))},
                        .oom = CgroupEventMetric{std::unexpected(
                            unavailable("memory.events", "memory.events"))},
                        .oom_kill = CgroupEventMetric{std::unexpected(
                            unavailable("memory.events", "memory.events"))},
                    },
                .composition =
                    CgroupMemoryComposition{
                        .anonymous = CgroupByteMetric{std::unexpected(
                            unavailable("memory.stat", "memory.stat"))},
                        .file_backed = CgroupByteMetric{std::unexpected(
                            unavailable("memory.stat", "memory.stat"))},
                    },
                .current_swap = CgroupByteMetric{std::unexpected(
                    unavailable("memory.swap.current", "memory.swap.current"))},
                .pressure =
                    CgroupMemoryPressure{
                        .some = CgroupMetric<CgroupPressureLine>{std::unexpected(
                            unavailable("memory.pressure", "memory.pressure"))},
                        .full = CgroupMetric<CgroupPressureLine>{std::unexpected(
                            unavailable("memory.pressure", "memory.pressure"))},
                    },
            },
    };
}

[[nodiscard]] std::string maximum_length_container_id(std::size_t index) {
    std::string id(64U, '0');
    constexpr char digits[] = "0123456789abcdef";
    for (std::size_t digit_index{}; digit_index < 3U; ++digit_index) {
        id[id.size() - 1U - digit_index] = digits[index & 0xFU];
        index >>= 4U;
    }
    return id;
}

} // namespace

int run_resource_benchmark() {
    const auto sequence = SamplingCount::create(1);
    if (!sequence.has_value()) {
        std::cerr << "Unable to create the benchmark sample sequence.\n";
        return 1;
    }

    std::string cgroup_path{"/"};
    cgroup_path.append(kSamplingMaximumSerializedCgroupPathBytes - cgroup_path.size(), 'x');
    std::vector<DockerContainerEvidence> containers;
    containers.reserve(kSamplingMaximumContainersPerSample);
    for (std::size_t index{}; index < kSamplingMaximumContainersPerSample; ++index) {
        const auto container_id = DockerContainerId::parse(maximum_length_container_id(index));
        if (!container_id.has_value()) {
            std::cerr << "Unable to create a benchmark container ID.\n";
            return 1;
        }
        containers.push_back(DockerContainerEvidence::create(
            maximal_unavailable_snapshot(*container_id, cgroup_path)));
    }

    const SamplingEvidenceSample sample = SamplingEvidenceSample::create(
        *sequence, std::chrono::milliseconds{0}, std::chrono::system_clock::time_point{},
        std::chrono::milliseconds{0}, std::move(containers), 0, {});
    const auto serialized = serialize_sample(sample);
    if (!serialized.has_value()) {
        std::cerr << "Serialization failed: " << serialized.error().detail << '\n';
        return 1;
    }
    if (serialized->size() > kSamplingRecordMaximumBytes) {
        std::cerr << "record_json_bytes=" << serialized->size() << '\n';
        std::cerr << "record_jsonl_bytes=" << serialized->size() + 1U << '\n';
        std::cerr << "record_limit_bytes=" << kSamplingRecordMaximumBytes << '\n';
        std::cerr << "parser_result=not_run\n";
        return 1;
    }

    const auto parsed = parse_evidence_record(*serialized, 1);
    if (!parsed.has_value()) {
        std::cerr << "record_json_bytes=" << serialized->size() << '\n';
        std::cerr << "record_jsonl_bytes=" << serialized->size() + 1U << '\n';
        std::cerr << "record_limit_bytes=" << kSamplingRecordMaximumBytes << '\n';
        std::cerr << "parser_result=rejected\n";
        return 1;
    }

    std::cout << "record_json_bytes=" << serialized->size() << '\n';
    std::cout << "record_jsonl_bytes=" << serialized->size() + 1U << '\n';
    std::cout << "record_limit_bytes=" << kSamplingRecordMaximumBytes << '\n';
    std::cout << "parser_result=accepted\n";
    return 0;
}
} // namespace memoptima::sampling

int main() { return memoptima::sampling::run_resource_benchmark(); }

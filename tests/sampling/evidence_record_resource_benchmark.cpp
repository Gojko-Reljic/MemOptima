#include "linux/cgroup_v2/docker_container_scanner_impl.hpp"

#include <memoptima/evidence_record_parser.hpp>
#include <memoptima/sampling/jsonl_serializer.hpp>
#include <memoptima/sampling/output_contract.hpp>
#include <memoptima/sampling/session_runner.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <unistd.h>

namespace memoptima::sampling {
namespace {

class ScopedBenchmarkDirectory final {
  public:
    explicit ScopedBenchmarkDirectory(std::filesystem::path path) : path_{std::move(path)} {}

    ~ScopedBenchmarkDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    [[nodiscard]] const std::filesystem::path &path() const noexcept { return path_; }

    ScopedBenchmarkDirectory(const ScopedBenchmarkDirectory &) = delete;
    ScopedBenchmarkDirectory &operator=(const ScopedBenchmarkDirectory &) = delete;

    ScopedBenchmarkDirectory(ScopedBenchmarkDirectory &&other) noexcept
        : path_{std::move(other.path_)} {
        other.path_.clear();
    }
    ScopedBenchmarkDirectory &operator=(ScopedBenchmarkDirectory &&) = delete;

  private:
    std::filesystem::path path_;
};

[[nodiscard]] std::string maximum_length_container_id(std::size_t index) {
    std::string id(64U, '0');
    constexpr char digits[] = "0123456789abcdef";
    for (std::size_t digit_index{}; digit_index < 3U; ++digit_index) {
        id[id.size() - 1U - digit_index] = digits[index & 0xFU];
        index >>= 4U;
    }
    return id;
}

[[nodiscard]] std::string invalid_directory_name(std::size_t index) {
    std::string name(255U, '\x01');
    constexpr char digits[] = "0123456789abcdef";
    for (std::size_t digit_index{}; digit_index < 3U; ++digit_index) {
        name[name.size() - 1U - digit_index] = digits[index & 0xFU];
        index >>= 4U;
    }
    return name;
}

[[nodiscard]] std::expected<ScopedBenchmarkDirectory, std::string> create_bounded_cgroup_root() {
    std::filesystem::path root = std::filesystem::temp_directory_path() /
                                 ("memoptima-evidence-record-" + std::to_string(::getpid()));
    if (root.string().size() >= kSamplingMaximumCgroupRootBytes) {
        return std::unexpected("The temporary directory path is too long for the benchmark root.");
    }

    while (root.string().size() < kSamplingMaximumCgroupRootBytes) {
        const std::size_t component_size =
            std::min(std::size_t{240}, kSamplingMaximumCgroupRootBytes - root.string().size() - 1U);
        root /= std::string(component_size, 'r');
    }
    if (root.string().size() != kSamplingMaximumCgroupRootBytes) {
        return std::unexpected("Unable to construct the bounded benchmark cgroup root.");
    }

    std::error_code error;
    std::filesystem::create_directories(root / "docker", error);
    if (error) {
        return std::unexpected("Unable to create the benchmark Docker cgroup directory: " +
                               error.message());
    }
    std::filesystem::create_directories(root / "system.slice", error);
    if (error) {
        return std::unexpected("Unable to create the benchmark systemd cgroup directory: " +
                               error.message());
    }
    return ScopedBenchmarkDirectory{std::move(root)};
}

[[nodiscard]] std::expected<void, std::string>
create_combined_writer_shape(const std::filesystem::path &root) {
    std::error_code error;
    for (std::size_t index{}; index < kSamplingMaximumContainersPerSample; ++index) {
        const std::filesystem::path path =
            root / "system.slice" / ("docker-" + maximum_length_container_id(index) + ".scope");
        std::filesystem::create_directory(path, error);
        if (error) {
            return std::unexpected("Unable to create a benchmark container cgroup: " +
                                   error.message());
        }
    }
    for (std::size_t index{}; index < kSamplingMaximumDiscoveryWarningsPerSample; ++index) {
        const std::filesystem::path path = root / "docker" / invalid_directory_name(index);
        std::filesystem::create_directory(path, error);
        if (error) {
            return std::unexpected("Unable to create a benchmark discovery-warning cgroup: " +
                                   error.message());
        }
    }
    return {};
}

[[nodiscard]] std::expected<SamplingEvidenceSample, std::string>
make_sample(const DockerContainerScanResult &scan_result) {
    const auto sequence = SamplingCount::create(1);
    if (!sequence.has_value()) {
        return std::unexpected("Unable to create the benchmark sample sequence.");
    }

    std::vector<DockerContainerEvidence> containers;
    containers.reserve(scan_result.containers.size());
    for (const DockerContainerMemorySnapshot &snapshot : scan_result.containers) {
        containers.push_back(DockerContainerEvidence::create(snapshot));
    }
    return SamplingEvidenceSample::create(
        *sequence, std::chrono::milliseconds{0}, std::chrono::system_clock::time_point{},
        std::chrono::milliseconds{0}, std::move(containers), scan_result.skipped_container_count,
        scan_result.warnings);
}

[[nodiscard]] std::expected<SamplingSessionConfiguration, std::string>
configuration(const std::filesystem::path &output_path) {
    const auto count = SamplingCount::create(1);
    const auto interval = SamplingInterval::create(std::chrono::milliseconds{100});
    if (!count.has_value() || !interval.has_value()) {
        return std::unexpected("Unable to create the benchmark sampling configuration.");
    }
    return SamplingSessionConfiguration{
        .count = *count,
        .interval = *interval,
        .output_path = output_path,
    };
}

[[nodiscard]] std::expected<std::vector<std::string>, std::string>
read_records(const std::filesystem::path &path) {
    std::ifstream input{path};
    if (!input.is_open()) {
        return std::unexpected("Unable to read the benchmark artifact.");
    }

    std::vector<std::string> records;
    std::string record;
    while (std::getline(input, record)) {
        records.push_back(std::move(record));
    }
    if (!input.eof()) {
        return std::unexpected("Unable to read every benchmark artifact record.");
    }
    return records;
}

} // namespace

int run_resource_benchmark() {
    const auto directory = create_bounded_cgroup_root();
    if (!directory.has_value()) {
        std::cerr << directory.error() << '\n';
        return 1;
    }
    const auto shape = create_combined_writer_shape(directory->path());
    if (!shape.has_value()) {
        std::cerr << shape.error() << '\n';
        return 1;
    }

    DockerContainerScanResult scan_result =
        linux::detail::scan_rootful_docker_containers_from_root(directory->path());
    if (scan_result.containers.size() != kSamplingMaximumContainersPerSample ||
        scan_result.warnings.size() != kSamplingMaximumDiscoveryWarningsPerSample) {
        std::cerr << "The scanner did not produce the required combined benchmark shape.\n";
        return 1;
    }

    const auto sample = make_sample(scan_result);
    if (!sample.has_value()) {
        std::cerr << sample.error() << '\n';
        return 1;
    }
    const auto serialized = serialize_sample(*sample);
    if (!serialized.has_value()) {
        std::cerr << "Serialization failed: " << serialized.error().detail << '\n';
        return 1;
    }
    const std::size_t combined_sample_json_bytes = serialized->size();
    if (combined_sample_json_bytes <= kSamplingRecordMaximumBytes) {
        std::cerr << "The combined benchmark sample did not exceed the per-record limit.\n";
        return 1;
    }

    const auto session_configuration = configuration(directory->path() / "evidence.jsonl");
    if (!session_configuration.has_value()) {
        std::cerr << session_configuration.error() << '\n';
        return 1;
    }
    const auto timestamp = std::chrono::system_clock::time_point{};
    bool scan_consumed{};
    const SamplingSessionDependencies dependencies{
        .preflight = [] { return std::expected<void, std::string>{}; },
        .scan_containers =
            [&] {
                scan_consumed = true;
                return std::move(scan_result);
            },
        .current_utc_time = [&] { return timestamp; },
        .current_steady_time = [] { return std::chrono::steady_clock::time_point{}; },
        .sleep_for = [](std::chrono::milliseconds) {},
        .stop_requested = [] { return false; },
    };
    const auto session_result = run_sampling_session(*session_configuration, dependencies);
    if (!session_result.has_value() || !scan_consumed ||
        session_result->outcome != SamplingSessionOutcome::failed ||
        session_result->completed_sample_count != 0U || !session_result->failure.has_value() ||
        session_result->failure->code != SamplingSessionFailureCode::output_size_limit_reached) {
        std::cerr
            << "The oversized combined sample did not produce the expected terminal result.\n";
        return 1;
    }

    const auto records = read_records(session_configuration->output_path);
    if (!records.has_value() || records->size() != 2U) {
        std::cerr << "The benchmark artifact did not retain exactly a start and terminal record.\n";
        return 1;
    }
    const auto start = parse_evidence_record(records->at(0), 1);
    const auto terminal = parse_evidence_record(records->at(1), 2);
    if (!start.has_value() || !terminal.has_value() ||
        start->type != EvidenceRecordType::session_start ||
        terminal->type != EvidenceRecordType::session_end) {
        std::cerr << "The benchmark artifact records were not valid session boundaries.\n";
        return 1;
    }

    std::cout << "combined_sample_json_bytes=" << combined_sample_json_bytes << '\n';
    std::cout << "record_limit_bytes=" << kSamplingRecordMaximumBytes << '\n';
    std::cout << "retained_containers=" << kSamplingMaximumContainersPerSample << '\n';
    std::cout << "scanner_warnings=" << kSamplingMaximumDiscoveryWarningsPerSample << '\n';
    std::cout << "terminal_record_result=accepted\n";
    return 0;
}
} // namespace memoptima::sampling

int main() { return memoptima::sampling::run_resource_benchmark(); }

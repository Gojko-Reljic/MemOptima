#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string_view>
#include <variant>

namespace memoptima::linux {

// The source order and names mirror ADR-074. Sampling maps this vocabulary to the artifact
// vocabulary without making this lower-level Linux API depend on artifact headers.
enum class CgroupMemoryV2Source : std::uint8_t {
    memory_current,
    memory_min,
    memory_low,
    memory_high,
    memory_max,
    memory_peak,
    memory_events,
    memory_events_local,
    memory_stat,
    memory_swap_current,
    memory_swap_high,
    memory_swap_max,
    memory_swap_peak,
    memory_swap_events,
    memory_pressure,
};

enum class CgroupMemoryV2Metric : std::uint8_t {
    current_bytes,
    min_bytes,
    low_bytes,
    high_bytes,
    max_bytes,
    peak_bytes,
    events_low,
    events_high,
    events_max,
    events_oom,
    events_oom_kill,
    events_oom_group_kill,
    events_local_low,
    events_local_high,
    events_local_max,
    events_local_oom,
    events_local_oom_kill,
    events_local_oom_group_kill,
    stat_anonymous_bytes,
    stat_file_backed_bytes,
    stat_inactive_file_bytes,
    stat_active_file_bytes,
    stat_shmem_bytes,
    stat_file_dirty_bytes,
    stat_file_writeback_bytes,
    stat_workingset_refault_anon,
    stat_workingset_refault_file,
    stat_pgmajfault,
    swap_current_bytes,
    swap_high_bytes,
    swap_max_bytes,
    swap_peak_bytes,
    swap_events_high,
    swap_events_max,
    swap_events_fail,
    psi_some,
    psi_full,
};

enum class CgroupMemoryV2UnavailableSourceCode : std::uint8_t {
    not_found,
    permission_denied,
    read_failed,
    size_limit_exceeded,
    invalid_syntax,
    duplicate_key,
    numeric_overflow,
};

enum class CgroupMemoryV2PathError : std::uint8_t { invalid_relative_path };

enum class CgroupMemoryV2MemoryLimitKind : std::uint8_t { finite, unlimited };

struct CgroupMemoryV2MemoryLimit {
    CgroupMemoryV2MemoryLimitKind kind;
    std::uint64_t bytes{};
};

struct CgroupMemoryV2PsiMeasurement {
    std::uint16_t average_10_centipercent;
    std::uint16_t average_60_centipercent;
    std::uint16_t average_300_centipercent;
    std::uint64_t total_microseconds;
};

using CgroupMemoryV2MetricValue =
    std::variant<std::uint64_t, CgroupMemoryV2MemoryLimit, CgroupMemoryV2PsiMeasurement>;

struct CgroupMemoryV2SourceAvailable {};
struct CgroupMemoryV2SourceNotExposed {};
struct CgroupMemoryV2SourceUnavailable {
    CgroupMemoryV2UnavailableSourceCode code;
};

// A source's final state is exclusive: only unavailable sources carry a diagnostic code.
using CgroupMemoryV2SourceState =
    std::variant<CgroupMemoryV2SourceAvailable, CgroupMemoryV2SourceNotExposed,
                 CgroupMemoryV2SourceUnavailable>;

inline constexpr std::size_t kCgroupMemoryV2SourceCount = 15U;
inline constexpr std::size_t kCgroupMemoryV2MetricCount = 37U;

struct CgroupMemoryV2Collection {
    std::array<CgroupMemoryV2SourceState, kCgroupMemoryV2SourceCount> sources;
    // A null value means not exposed. If its source is unavailable or not exposed, that source
    // state explains the metric; otherwise the key was absent from a valid source file.
    std::array<std::optional<CgroupMemoryV2MetricValue>, kCgroupMemoryV2MetricCount> metrics;

    [[nodiscard]] const CgroupMemoryV2SourceState &at(CgroupMemoryV2Source source) const;
    [[nodiscard]] const std::optional<CgroupMemoryV2MetricValue> &
    at(CgroupMemoryV2Metric metric) const;
};

[[nodiscard]] std::string_view cgroup_memory_v2_source_name(CgroupMemoryV2Source source);
[[nodiscard]] std::optional<CgroupMemoryV2Source>
cgroup_memory_v2_source_from_name(std::string_view name);
[[nodiscard]] std::string_view
cgroup_memory_v2_unavailable_source_code_name(CgroupMemoryV2UnavailableSourceCode code);
[[nodiscard]] std::optional<CgroupMemoryV2UnavailableSourceCode>
cgroup_memory_v2_unavailable_source_code_from_name(std::string_view name);
[[nodiscard]] CgroupMemoryV2UnavailableSourceCode
map_cgroup_memory_v2_read_errno(int error_number) noexcept;
[[nodiscard]] CgroupMemoryV2Source cgroup_memory_v2_metric_source(CgroupMemoryV2Metric metric);
[[nodiscard]] bool cgroup_memory_v2_metric_accepts_unlimited(CgroupMemoryV2Metric metric);

[[nodiscard]] std::expected<CgroupMemoryV2Collection, CgroupMemoryV2PathError>
collect_cgroup_memory_v2(const std::filesystem::path &cgroup_root,
                         const std::filesystem::path &relative_cgroup_path);

} // namespace memoptima::linux

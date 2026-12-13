#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace memoptima::linux::detail {

// This private vocabulary mirrors ADR-074 without making the linux layer depend on evidence.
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

enum class CgroupMemoryV2UnavailableSourceCode : std::uint8_t {
    not_found,
    permission_denied,
    read_failed,
    size_limit_exceeded,
    invalid_syntax,
    duplicate_key,
    numeric_overflow,
};

struct CgroupMemoryV2SourceContents {
    std::string text;
};

struct CgroupMemoryV2SourceProvisionallyNotExposed {};

struct CgroupMemoryV2SourceUnavailable {
    CgroupMemoryV2UnavailableSourceCode code;
};

using CgroupMemoryV2SourceRead =
    std::variant<CgroupMemoryV2SourceContents, CgroupMemoryV2SourceProvisionallyNotExposed,
                 CgroupMemoryV2SourceUnavailable>;

inline constexpr std::size_t kCgroupMemoryV2SourceCount = 15U;

struct CgroupMemoryV2CollectedSources {
    std::array<CgroupMemoryV2SourceRead, kCgroupMemoryV2SourceCount> reads;

    [[nodiscard]] const CgroupMemoryV2SourceRead &at(CgroupMemoryV2Source source) const;
};

struct CgroupMemoryV2Directory {
    std::filesystem::path cgroup_root;
    std::filesystem::path relative_cgroup_path;
};

// The collector owns this narrow seam so its state-machine tests do not depend on host errno
// behavior or timing. The real implementation keeps one directory descriptor open per scan.
class CgroupMemoryV2SourceReader {
  public:
    virtual ~CgroupMemoryV2SourceReader() = default;

    [[nodiscard]] virtual std::expected<void, int>
    open_directory(const CgroupMemoryV2Directory &directory) = 0;
    [[nodiscard]] virtual std::expected<std::string, int>
    read_source(std::string_view source_name, std::size_t maximum_bytes) = 0;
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

// Reads each schema-v2 source through one directory descriptor. This overload exists so state
// machine tests can script open and read outcomes independently of host filesystem behavior.
[[nodiscard]] CgroupMemoryV2CollectedSources
collect_cgroup_memory_v2_sources(CgroupMemoryV2SourceReader &reader,
                                 const CgroupMemoryV2Directory &directory);
[[nodiscard]] CgroupMemoryV2CollectedSources
collect_cgroup_memory_v2_sources(const CgroupMemoryV2Directory &directory);

} // namespace memoptima::linux::detail

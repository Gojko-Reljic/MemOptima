#pragma once

#include <memoptima/linux/cgroup_memory_v2_collection.hpp>

#include <array>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <variant>

namespace memoptima::linux::detail {

struct CgroupMemoryV2SourceContents {
    std::string text;
};

struct CgroupMemoryV2SourceProvisionallyNotExposed {};

struct CgroupMemoryV2RawSourceUnavailable {
    CgroupMemoryV2UnavailableSourceCode code;
};

using CgroupMemoryV2SourceRead =
    std::variant<CgroupMemoryV2SourceContents, CgroupMemoryV2SourceProvisionallyNotExposed,
                 CgroupMemoryV2RawSourceUnavailable>;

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

[[nodiscard]] std::string_view raw_cgroup_memory_v2_source_name(CgroupMemoryV2Source source);
[[nodiscard]] std::optional<CgroupMemoryV2Source>
raw_cgroup_memory_v2_source_from_name(std::string_view name);
[[nodiscard]] std::string_view
raw_cgroup_memory_v2_unavailable_source_code_name(CgroupMemoryV2UnavailableSourceCode code);
[[nodiscard]] std::optional<CgroupMemoryV2UnavailableSourceCode>
raw_cgroup_memory_v2_unavailable_source_code_from_name(std::string_view name);
[[nodiscard]] CgroupMemoryV2UnavailableSourceCode
raw_map_cgroup_memory_v2_read_errno(int error_number) noexcept;

// Reads each schema-v2 source through one directory descriptor. This overload exists so state
// machine tests can script open and read outcomes independently of host filesystem behavior.
[[nodiscard]] CgroupMemoryV2CollectedSources
collect_cgroup_memory_v2_sources(CgroupMemoryV2SourceReader &reader,
                                 const CgroupMemoryV2Directory &directory);
[[nodiscard]] CgroupMemoryV2CollectedSources
collect_cgroup_memory_v2_sources(const CgroupMemoryV2Directory &directory);

// Private test seam: returns the same finalized public result as the production entry point but
// accepts scripted source reads. It is intentionally not part of the installed Linux interface.
[[nodiscard]] std::expected<CgroupMemoryV2Collection, CgroupMemoryV2PathError>
collect_cgroup_memory_v2(CgroupMemoryV2SourceReader &reader,
                         const CgroupMemoryV2Directory &directory);

} // namespace memoptima::linux::detail

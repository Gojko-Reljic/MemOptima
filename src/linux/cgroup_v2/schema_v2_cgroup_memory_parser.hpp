#pragma once

#include "linux/cgroup_v2/schema_v2_cgroup_memory_collector.hpp"

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace memoptima::linux::detail {

struct SchemaV2CgroupKeyValue {
    std::string key;
    std::uint64_t value;
};

struct SchemaV2PsiLine {
    std::uint64_t avg10_centipercent;
    std::uint64_t avg60_centipercent;
    std::uint64_t avg300_centipercent;
    std::uint64_t total_microseconds;
};

struct SchemaV2Psi {
    SchemaV2PsiLine some;
    std::optional<SchemaV2PsiLine> full;
};

struct SchemaV2MemoryLimit {
    std::optional<std::uint64_t> finite_bytes;
};

[[nodiscard]] std::expected<std::vector<SchemaV2CgroupKeyValue>,
                            CgroupMemoryV2UnavailableSourceCode>
parse_schema_v2_cgroup_key_values(std::string_view text,
                                  std::span<const std::string_view> collected_keys);
[[nodiscard]] std::expected<SchemaV2MemoryLimit, CgroupMemoryV2UnavailableSourceCode>
parse_schema_v2_memory_limit(std::string_view text, bool accepts_unlimited);
[[nodiscard]] std::expected<SchemaV2Psi, CgroupMemoryV2UnavailableSourceCode>
parse_schema_v2_memory_pressure(std::string_view text);

} // namespace memoptima::linux::detail

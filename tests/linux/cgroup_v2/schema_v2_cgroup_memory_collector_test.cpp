#include "linux/cgroup_v2/schema_v2_cgroup_memory_collector.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cerrno>
#include <string_view>

namespace memoptima::linux::detail {
namespace {

TEST(SchemaV2CgroupMemoryCollector, DefinesTheFifteenSourceNamesInAdrOrder) {
    constexpr std::array sources{
        CgroupMemoryV2Source::memory_current,   CgroupMemoryV2Source::memory_min,
        CgroupMemoryV2Source::memory_low,       CgroupMemoryV2Source::memory_high,
        CgroupMemoryV2Source::memory_max,       CgroupMemoryV2Source::memory_peak,
        CgroupMemoryV2Source::memory_events,    CgroupMemoryV2Source::memory_events_local,
        CgroupMemoryV2Source::memory_stat,      CgroupMemoryV2Source::memory_swap_current,
        CgroupMemoryV2Source::memory_swap_high, CgroupMemoryV2Source::memory_swap_max,
        CgroupMemoryV2Source::memory_swap_peak, CgroupMemoryV2Source::memory_swap_events,
        CgroupMemoryV2Source::memory_pressure,
    };
    constexpr std::array<std::string_view, sources.size()> names{
        "memory.current",   "memory.min",          "memory.low",       "memory.high",
        "memory.max",       "memory.peak",         "memory.events",    "memory.events.local",
        "memory.stat",      "memory.swap.current", "memory.swap.high", "memory.swap.max",
        "memory.swap.peak", "memory.swap.events",  "memory.pressure",
    };

    for (std::size_t index{}; index < sources.size(); ++index) {
        EXPECT_EQ(cgroup_memory_v2_source_name(sources[index]), names[index]);
        EXPECT_EQ(cgroup_memory_v2_source_from_name(names[index]), sources[index]);
    }
}

TEST(SchemaV2CgroupMemoryCollector, DefinesTheSevenUnavailableSourceCodes) {
    constexpr std::array codes{
        CgroupMemoryV2UnavailableSourceCode::not_found,
        CgroupMemoryV2UnavailableSourceCode::permission_denied,
        CgroupMemoryV2UnavailableSourceCode::read_failed,
        CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded,
        CgroupMemoryV2UnavailableSourceCode::invalid_syntax,
        CgroupMemoryV2UnavailableSourceCode::duplicate_key,
        CgroupMemoryV2UnavailableSourceCode::numeric_overflow,
    };
    constexpr std::array<std::string_view, codes.size()> names{
        "not_found",      "permission_denied", "read_failed",      "size_limit_exceeded",
        "invalid_syntax", "duplicate_key",     "numeric_overflow",
    };

    for (std::size_t index{}; index < codes.size(); ++index) {
        EXPECT_EQ(cgroup_memory_v2_unavailable_source_code_name(codes[index]), names[index]);
        EXPECT_EQ(cgroup_memory_v2_unavailable_source_code_from_name(names[index]), codes[index]);
    }
}

TEST(SchemaV2CgroupMemoryCollector, MapsReadErrnosToTheCanonicalDiagnosticCodes) {
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(ENOENT),
              CgroupMemoryV2UnavailableSourceCode::not_found);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EACCES),
              CgroupMemoryV2UnavailableSourceCode::permission_denied);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EPERM),
              CgroupMemoryV2UnavailableSourceCode::permission_denied);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EIO),
              CgroupMemoryV2UnavailableSourceCode::read_failed);
}

} // namespace
} // namespace memoptima::linux::detail

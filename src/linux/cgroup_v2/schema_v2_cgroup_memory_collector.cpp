#include "linux/cgroup_v2/schema_v2_cgroup_memory_collector.hpp"

#include <array>
#include <cerrno>

namespace memoptima::linux::detail {
namespace {

template <typename Value> struct NamedValue {
    Value value;
    std::string_view name;
};

constexpr std::array kSources{
    NamedValue{CgroupMemoryV2Source::memory_current, "memory.current"},
    NamedValue{CgroupMemoryV2Source::memory_min, "memory.min"},
    NamedValue{CgroupMemoryV2Source::memory_low, "memory.low"},
    NamedValue{CgroupMemoryV2Source::memory_high, "memory.high"},
    NamedValue{CgroupMemoryV2Source::memory_max, "memory.max"},
    NamedValue{CgroupMemoryV2Source::memory_peak, "memory.peak"},
    NamedValue{CgroupMemoryV2Source::memory_events, "memory.events"},
    NamedValue{CgroupMemoryV2Source::memory_events_local, "memory.events.local"},
    NamedValue{CgroupMemoryV2Source::memory_stat, "memory.stat"},
    NamedValue{CgroupMemoryV2Source::memory_swap_current, "memory.swap.current"},
    NamedValue{CgroupMemoryV2Source::memory_swap_high, "memory.swap.high"},
    NamedValue{CgroupMemoryV2Source::memory_swap_max, "memory.swap.max"},
    NamedValue{CgroupMemoryV2Source::memory_swap_peak, "memory.swap.peak"},
    NamedValue{CgroupMemoryV2Source::memory_swap_events, "memory.swap.events"},
    NamedValue{CgroupMemoryV2Source::memory_pressure, "memory.pressure"},
};

constexpr std::array kUnavailableCodes{
    NamedValue{CgroupMemoryV2UnavailableSourceCode::not_found, "not_found"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::permission_denied, "permission_denied"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::read_failed, "read_failed"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded, "size_limit_exceeded"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::invalid_syntax, "invalid_syntax"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::duplicate_key, "duplicate_key"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::numeric_overflow, "numeric_overflow"},
};

template <typename Value, std::size_t Size>
[[nodiscard]] std::string_view name_for(const std::array<NamedValue<Value>, Size> &values,
                                        Value value) {
    for (const auto &entry : values)
        if (entry.value == value)
            return entry.name;
    return {};
}

template <typename Value, std::size_t Size>
[[nodiscard]] std::optional<Value> value_for(const std::array<NamedValue<Value>, Size> &values,
                                             std::string_view name) {
    for (const auto &entry : values)
        if (entry.name == name)
            return entry.value;
    return std::nullopt;
}

} // namespace

std::string_view cgroup_memory_v2_source_name(CgroupMemoryV2Source source) {
    return name_for(kSources, source);
}

std::optional<CgroupMemoryV2Source> cgroup_memory_v2_source_from_name(const std::string_view name) {
    return value_for(kSources, name);
}

std::string_view
cgroup_memory_v2_unavailable_source_code_name(CgroupMemoryV2UnavailableSourceCode code) {
    return name_for(kUnavailableCodes, code);
}

std::optional<CgroupMemoryV2UnavailableSourceCode>
cgroup_memory_v2_unavailable_source_code_from_name(const std::string_view name) {
    return value_for(kUnavailableCodes, name);
}

CgroupMemoryV2UnavailableSourceCode
map_cgroup_memory_v2_read_errno(const int error_number) noexcept {
    if (error_number == ENOENT)
        return CgroupMemoryV2UnavailableSourceCode::not_found;
    if (error_number == EACCES || error_number == EPERM)
        return CgroupMemoryV2UnavailableSourceCode::permission_denied;
    return CgroupMemoryV2UnavailableSourceCode::read_failed;
}

} // namespace memoptima::linux::detail

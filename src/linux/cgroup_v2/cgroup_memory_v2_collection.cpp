#include <memoptima/linux/cgroup_memory_v2_collection.hpp>

#include "linux/cgroup_v2/schema_v2_cgroup_memory_collector.hpp"
#include "linux/cgroup_v2/schema_v2_cgroup_memory_parser.hpp"

#include <array>
#include <ranges>
#include <string_view>

namespace memoptima::linux {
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

constexpr std::array kMetricSources{
    CgroupMemoryV2Source::memory_current,      CgroupMemoryV2Source::memory_min,
    CgroupMemoryV2Source::memory_low,          CgroupMemoryV2Source::memory_high,
    CgroupMemoryV2Source::memory_max,          CgroupMemoryV2Source::memory_peak,
    CgroupMemoryV2Source::memory_events,       CgroupMemoryV2Source::memory_events,
    CgroupMemoryV2Source::memory_events,       CgroupMemoryV2Source::memory_events,
    CgroupMemoryV2Source::memory_events,       CgroupMemoryV2Source::memory_events,
    CgroupMemoryV2Source::memory_events_local, CgroupMemoryV2Source::memory_events_local,
    CgroupMemoryV2Source::memory_events_local, CgroupMemoryV2Source::memory_events_local,
    CgroupMemoryV2Source::memory_events_local, CgroupMemoryV2Source::memory_events_local,
    CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
    CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
    CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
    CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
    CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
    CgroupMemoryV2Source::memory_swap_current, CgroupMemoryV2Source::memory_swap_high,
    CgroupMemoryV2Source::memory_swap_max,     CgroupMemoryV2Source::memory_swap_peak,
    CgroupMemoryV2Source::memory_swap_events,  CgroupMemoryV2Source::memory_swap_events,
    CgroupMemoryV2Source::memory_swap_events,  CgroupMemoryV2Source::memory_pressure,
    CgroupMemoryV2Source::memory_pressure,
};

constexpr std::array<std::string_view, 6> kEventKeys{"low", "high",     "max",
                                                     "oom", "oom_kill", "oom_group_kill"};
constexpr std::array<std::string_view, 10> kStatKeys{
    "anon",
    "file",
    "inactive_file",
    "active_file",
    "shmem",
    "file_dirty",
    "file_writeback",
    "workingset_refault_anon",
    "workingset_refault_file",
    "pgmajfault",
};
constexpr std::array<std::string_view, 3> kSwapEventKeys{"high", "max", "fail"};

[[nodiscard]] constexpr std::size_t index(const CgroupMemoryV2Source source) {
    return static_cast<std::size_t>(source);
}
[[nodiscard]] constexpr std::size_t index(const CgroupMemoryV2Metric metric) {
    return static_cast<std::size_t>(metric);
}

template <typename Value, std::size_t Size>
[[nodiscard]] std::string_view name_for(const std::array<NamedValue<Value>, Size> &values,
                                        const Value value) {
    for (const auto &entry : values)
        if (entry.value == value)
            return entry.name;
    return {};
}

template <typename Value, std::size_t Size>
[[nodiscard]] std::optional<Value> value_for(const std::array<NamedValue<Value>, Size> &values,
                                             const std::string_view name) {
    for (const auto &entry : values)
        if (entry.name == name)
            return entry.value;
    return std::nullopt;
}

[[nodiscard]] bool valid_relative_path(const std::filesystem::path &path) {
    if (path.empty() || path.is_absolute())
        return false;
    for (const auto &component : path) {
        const std::string text = component.string();
        if (text.empty() || text == "." || text == "..")
            return false;
    }
    return true;
}

void set_unavailable(CgroupMemoryV2Collection &collection, const CgroupMemoryV2Source source,
                     const CgroupMemoryV2UnavailableSourceCode code) {
    collection.sources[index(source)] = CgroupMemoryV2SourceUnavailable{.code = code};
}

void set_not_exposed(CgroupMemoryV2Collection &collection, const CgroupMemoryV2Source source) {
    collection.sources[index(source)] = CgroupMemoryV2SourceNotExposed{};
}

void set_available(CgroupMemoryV2Collection &collection, const CgroupMemoryV2Source source) {
    collection.sources[index(source)] = CgroupMemoryV2SourceAvailable{};
}

void store_key_values(CgroupMemoryV2Collection &collection, const std::size_t first_metric,
                      const std::vector<detail::SchemaV2CgroupKeyValue> &values,
                      const std::span<const std::string_view> keys) {
    for (const auto &value : values) {
        const auto found = std::ranges::find(keys, std::string_view{value.key});
        if (found != keys.end())
            collection.metrics[first_metric + static_cast<std::size_t>(found - keys.begin())] =
                value.value;
    }
}

void parse_limit(CgroupMemoryV2Collection &collection, const CgroupMemoryV2Source source,
                 const CgroupMemoryV2Metric metric, const std::string_view text,
                 const bool accepts_unlimited) {
    const auto parsed = detail::parse_schema_v2_memory_limit(text, accepts_unlimited);
    if (!parsed.has_value()) {
        set_unavailable(collection, source, parsed.error());
        return;
    }
    set_available(collection, source);
    const auto limit = CgroupMemoryV2MemoryLimit{
        .kind = parsed->finite_bytes.has_value() ? CgroupMemoryV2MemoryLimitKind::finite
                                                 : CgroupMemoryV2MemoryLimitKind::unlimited,
        .bytes = parsed->finite_bytes.value_or(0U)};
    if (accepts_unlimited)
        collection.metrics[index(metric)] = limit;
    else
        collection.metrics[index(metric)] = limit.bytes;
}

void parse_key_values(CgroupMemoryV2Collection &collection, const CgroupMemoryV2Source source,
                      const std::string_view text, const std::size_t first_metric,
                      const std::span<const std::string_view> keys) {
    const auto parsed = detail::parse_schema_v2_cgroup_key_values(text, keys);
    if (!parsed.has_value()) {
        set_unavailable(collection, source, parsed.error());
        return;
    }
    set_available(collection, source);
    store_key_values(collection, first_metric, *parsed, keys);
}

void parse_source(CgroupMemoryV2Collection &collection, const CgroupMemoryV2Source source,
                  const std::string_view text) {
    switch (source) {
    case CgroupMemoryV2Source::memory_current:
        parse_limit(collection, source, CgroupMemoryV2Metric::current_bytes, text, false);
        return;
    case CgroupMemoryV2Source::memory_min:
        parse_limit(collection, source, CgroupMemoryV2Metric::min_bytes, text, true);
        return;
    case CgroupMemoryV2Source::memory_low:
        parse_limit(collection, source, CgroupMemoryV2Metric::low_bytes, text, true);
        return;
    case CgroupMemoryV2Source::memory_high:
        parse_limit(collection, source, CgroupMemoryV2Metric::high_bytes, text, true);
        return;
    case CgroupMemoryV2Source::memory_max:
        parse_limit(collection, source, CgroupMemoryV2Metric::max_bytes, text, true);
        return;
    case CgroupMemoryV2Source::memory_peak:
        parse_limit(collection, source, CgroupMemoryV2Metric::peak_bytes, text, false);
        return;
    case CgroupMemoryV2Source::memory_events:
        parse_key_values(collection, source, text, index(CgroupMemoryV2Metric::events_low),
                         kEventKeys);
        return;
    case CgroupMemoryV2Source::memory_events_local:
        parse_key_values(collection, source, text, index(CgroupMemoryV2Metric::events_local_low),
                         kEventKeys);
        return;
    case CgroupMemoryV2Source::memory_stat:
        parse_key_values(collection, source, text,
                         index(CgroupMemoryV2Metric::stat_anonymous_bytes), kStatKeys);
        return;
    case CgroupMemoryV2Source::memory_swap_current:
        parse_limit(collection, source, CgroupMemoryV2Metric::swap_current_bytes, text, false);
        return;
    case CgroupMemoryV2Source::memory_swap_high:
        parse_limit(collection, source, CgroupMemoryV2Metric::swap_high_bytes, text, true);
        return;
    case CgroupMemoryV2Source::memory_swap_max:
        parse_limit(collection, source, CgroupMemoryV2Metric::swap_max_bytes, text, true);
        return;
    case CgroupMemoryV2Source::memory_swap_peak:
        parse_limit(collection, source, CgroupMemoryV2Metric::swap_peak_bytes, text, false);
        return;
    case CgroupMemoryV2Source::memory_swap_events:
        parse_key_values(collection, source, text, index(CgroupMemoryV2Metric::swap_events_high),
                         kSwapEventKeys);
        return;
    case CgroupMemoryV2Source::memory_pressure: {
        const auto parsed = detail::parse_schema_v2_memory_pressure(text);
        if (!parsed.has_value()) {
            set_unavailable(collection, source, parsed.error());
            return;
        }
        set_available(collection, source);
        const auto to_public = [](const detail::SchemaV2PsiLine &line) {
            return CgroupMemoryV2PsiMeasurement{
                .average_10_centipercent = static_cast<std::uint16_t>(line.avg10_centipercent),
                .average_60_centipercent = static_cast<std::uint16_t>(line.avg60_centipercent),
                .average_300_centipercent = static_cast<std::uint16_t>(line.avg300_centipercent),
                .total_microseconds = line.total_microseconds};
        };
        collection.metrics[index(CgroupMemoryV2Metric::psi_some)] = to_public(parsed->some);
        if (parsed->full.has_value())
            collection.metrics[index(CgroupMemoryV2Metric::psi_full)] = to_public(*parsed->full);
        return;
    }
    }
}

} // namespace

const CgroupMemoryV2SourceState &
CgroupMemoryV2Collection::at(const CgroupMemoryV2Source source) const {
    return sources.at(index(source));
}

const std::optional<CgroupMemoryV2MetricValue> &
CgroupMemoryV2Collection::at(const CgroupMemoryV2Metric metric) const {
    return metrics.at(index(metric));
}

std::string_view cgroup_memory_v2_source_name(const CgroupMemoryV2Source source) {
    return name_for(kSources, source);
}
std::optional<CgroupMemoryV2Source> cgroup_memory_v2_source_from_name(const std::string_view name) {
    return value_for(kSources, name);
}
std::string_view
cgroup_memory_v2_unavailable_source_code_name(const CgroupMemoryV2UnavailableSourceCode code) {
    return name_for(kUnavailableCodes, code);
}
std::optional<CgroupMemoryV2UnavailableSourceCode>
cgroup_memory_v2_unavailable_source_code_from_name(const std::string_view name) {
    return value_for(kUnavailableCodes, name);
}
CgroupMemoryV2UnavailableSourceCode
map_cgroup_memory_v2_read_errno(const int error_number) noexcept {
    return detail::raw_map_cgroup_memory_v2_read_errno(error_number);
}
CgroupMemoryV2Source cgroup_memory_v2_metric_source(const CgroupMemoryV2Metric metric) {
    return kMetricSources.at(index(metric));
}
bool cgroup_memory_v2_metric_accepts_unlimited(const CgroupMemoryV2Metric metric) {
    return metric == CgroupMemoryV2Metric::min_bytes || metric == CgroupMemoryV2Metric::low_bytes ||
           metric == CgroupMemoryV2Metric::high_bytes ||
           metric == CgroupMemoryV2Metric::max_bytes ||
           metric == CgroupMemoryV2Metric::swap_high_bytes ||
           metric == CgroupMemoryV2Metric::swap_max_bytes;
}

std::expected<CgroupMemoryV2Collection, CgroupMemoryV2PathError>
detail::collect_cgroup_memory_v2(CgroupMemoryV2SourceReader &reader,
                                 const CgroupMemoryV2Directory &directory) {
    if (!valid_relative_path(directory.relative_cgroup_path))
        return std::unexpected(CgroupMemoryV2PathError::invalid_relative_path);

    const auto collected = collect_cgroup_memory_v2_sources(reader, directory);
    CgroupMemoryV2Collection result{};
    for (const auto &definition : kSources) {
        const auto source = definition.value;
        const auto &read = collected.at(source);
        if (const auto *contents = std::get_if<detail::CgroupMemoryV2SourceContents>(&read)) {
            parse_source(result, source, contents->text);
        } else if (std::holds_alternative<detail::CgroupMemoryV2SourceProvisionallyNotExposed>(
                       read)) {
            set_not_exposed(result, source);
        } else {
            set_unavailable(result, source,
                            std::get<detail::CgroupMemoryV2RawSourceUnavailable>(read).code);
        }
    }
    return result;
}

std::expected<CgroupMemoryV2Collection, CgroupMemoryV2PathError>
collect_cgroup_memory_v2(const std::filesystem::path &cgroup_root,
                         const std::filesystem::path &relative_cgroup_path) {
    if (!valid_relative_path(relative_cgroup_path))
        return std::unexpected(CgroupMemoryV2PathError::invalid_relative_path);

    const detail::CgroupMemoryV2Directory directory{.cgroup_root = cgroup_root,
                                                    .relative_cgroup_path = relative_cgroup_path};
    const auto collected = detail::collect_cgroup_memory_v2_sources(directory);
    CgroupMemoryV2Collection result{};
    for (const auto &definition : kSources) {
        const auto source = definition.value;
        const auto &read = collected.at(source);
        if (const auto *contents = std::get_if<detail::CgroupMemoryV2SourceContents>(&read)) {
            parse_source(result, source, contents->text);
        } else if (std::holds_alternative<detail::CgroupMemoryV2SourceProvisionallyNotExposed>(
                       read)) {
            set_not_exposed(result, source);
        } else {
            set_unavailable(result, source,
                            std::get<detail::CgroupMemoryV2RawSourceUnavailable>(read).code);
        }
    }
    return result;
}

} // namespace memoptima::linux

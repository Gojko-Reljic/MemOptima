#include "evidence_record_parser_internal.hpp"
#include <algorithm>
#include <charconv>
#include <string>

namespace memoptima::detail {
using Json = nlohmann::ordered_json;
std::optional<std::uint64_t> unsigned_decimal(const Json &value) {
    if (!value.is_string())
        return {};
    const auto &s = value.get_ref<const std::string &>();
    if (s.empty() || (s.size() > 1 && s.front() == '0'))
        return {};
    std::uint64_t number{};
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), number);
    if (ec != std::errc{} || end != s.data() + s.size())
        return {};
    return number;
}

namespace {
bool decode_v2_value(const Json &value, artifact::ArtifactMemoryMetric metric,
                     evidence::ArtifactSchemaV2MemorySignal &signal) {
    using Metric = artifact::ArtifactMemoryMetric;
    using Kind = artifact::ArtifactFiniteOrUnlimitedMemoryLimitKind;
    if (metric == Metric::psi_some || metric == Metric::psi_full) {
        if (!value.is_object() || value.size() != 4)
            return false;
        const auto field = [&](std::string_view key) {
            return value.contains(key) ? unsigned_decimal(value.at(key)) : std::nullopt;
        };
        const auto a = field("avg10_centipercent"), b = field("avg60_centipercent"),
                   c = field("avg300_centipercent"), total = field("total_microseconds");
        if (!a || !b || !c || !total || *a > 10000 || *b > 10000 || *c > 10000)
            return false;
        signal = evidence::ArtifactPsiMeasurement{static_cast<std::uint16_t>(*a),
                                                  static_cast<std::uint16_t>(*b),
                                                  static_cast<std::uint16_t>(*c), *total};
        return true;
    }
    const bool limit = artifact::artifact_memory_metric_accepts_unlimited(metric);
    if (limit && value == "max") {
        signal = artifact::ArtifactFiniteOrUnlimitedMemoryLimit{Kind::unlimited};
        return true;
    }
    const auto number = unsigned_decimal(value);
    if (!number)
        return false;
    if (limit)
        signal = artifact::ArtifactFiniteOrUnlimitedMemoryLimit{Kind::finite, *number};
    else
        signal = *number;
    return true;
}

bool decode_v2_diagnostics(const Json &memory, evidence::ArtifactSchemaV2Memory &out) {
    if (!memory.contains("not_exposed_metrics") || !memory.at("not_exposed_metrics").is_array() ||
        !memory.contains("unavailable_sources") || !memory.at("unavailable_sources").is_array())
        return false;
    for (const auto &name : memory.at("not_exposed_metrics")) {
        if (!name.is_string())
            return false;
        const auto metric =
            artifact::artifact_memory_metric_from_name(name.get_ref<const std::string &>());
        if (!metric ||
            (!out.not_exposed_metrics.empty() && *metric <= out.not_exposed_metrics.back()))
            return false;
        out.not_exposed_metrics.push_back(*metric);
    }
    for (const auto &item : memory.at("unavailable_sources")) {
        if (!item.is_object() || item.size() != 3 || !item.contains("source") ||
            !item.contains("code") || !item.contains("detail") || !item.at("source").is_string() ||
            !item.at("code").is_string())
            return false;
        const auto source = artifact::artifact_memory_source_from_name(
            item.at("source").get_ref<const std::string &>());
        const auto code = artifact::artifact_unavailable_source_code_from_name(
            item.at("code").get_ref<const std::string &>());
        if (!source || !code ||
            (!out.unavailable_sources.empty() && *source <= out.unavailable_sources.back().source))
            return false;
        const auto detail = artifact::artifact_unavailable_source_canonical_detail(*code);
        if (item.at("detail") != detail)
            return false;
        out.unavailable_sources.push_back({*source, *code, std::string(detail)});
    }
    return true;
}

} // namespace

// Requiring every vocabulary path and each group's exact size closes the schema
// independently of the order of object members on the wire.
bool decode_v2_memory(const Json &memory, evidence::ArtifactSchemaV2Memory &out) {
    if (!memory.is_object() || memory.size() != 13 || !decode_v2_diagnostics(memory, out))
        return false;
    const auto group = [](const Json &parent, std::string_view key, std::size_t size) {
        return parent.contains(key) && parent.at(key).is_object() && parent.at(key).size() == size;
    };
    if (!group(memory, "events", 6) || !group(memory, "events_local", 6) ||
        !group(memory, "stat", 10) || !group(memory, "swap", 5) ||
        !group(memory.at("swap"), "events", 3) || !group(memory, "psi", 2))
        return false;
    for (std::size_t i = 0; i < out.signals.size(); ++i) {
        const auto metric = static_cast<artifact::ArtifactMemoryMetric>(i);
        auto path = artifact::artifact_memory_metric_name(metric).substr(
            std::string_view{"memory."}.size());
        const Json *value = &memory;
        while (true) {
            const auto dot = path.find('.');
            const auto key = path.substr(0, dot);
            if (!value->contains(key))
                return false;
            value = &value->at(key);
            if (dot == std::string_view::npos)
                break;
            path.remove_prefix(dot + 1);
        }
        const auto source = artifact::artifact_memory_metric_source(metric);
        if (!source.has_value())
            return false;
        const bool absent = std::ranges::binary_search(out.not_exposed_metrics, metric);
        const bool unavailable =
            std::ranges::binary_search(out.unavailable_sources, *source, {},
                                       &evidence::ArtifactUnavailableSourceDiagnostic::source);
        if (value->is_null()) {
            if (absent == unavailable)
                return false;
            if (absent)
                out.signals[i] = evidence::ArtifactMemoryMetricNotExposed{metric};
            else
                out.signals[i] = evidence::ArtifactMemoryMetricUnavailable{*source};
        } else if (absent || unavailable || !decode_v2_value(*value, metric, out.signals[i]))
            return false;
    }
    return true;
}

} // namespace memoptima::detail

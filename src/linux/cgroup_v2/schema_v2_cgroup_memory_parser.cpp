#include "linux/cgroup_v2/schema_v2_cgroup_memory_parser.hpp"

#include <algorithm>
#include <array>
#include <charconv>

namespace memoptima::linux::detail {
namespace {

[[nodiscard]] std::expected<std::uint64_t, CgroupMemoryV2UnavailableSourceCode>
parse_unsigned(const std::string_view text) {
    std::uint64_t value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error == std::errc::result_out_of_range)
        return std::unexpected(CgroupMemoryV2UnavailableSourceCode::numeric_overflow);
    if (error != std::errc{} || end != text.data() + text.size())
        return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    return value;
}

[[nodiscard]] std::expected<std::uint64_t, CgroupMemoryV2UnavailableSourceCode>
parse_centipercent(const std::string_view text) {
    const std::size_t point = text.find('.');
    if (point == std::string_view::npos || text.find('.', point + 1U) != std::string_view::npos ||
        text.size() != point + 3U)
        return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    const auto whole = parse_unsigned(text.substr(0, point));
    const auto fraction = parse_unsigned(text.substr(point + 1U));
    if (!whole.has_value())
        return std::unexpected(whole.error());
    if (!fraction.has_value())
        return std::unexpected(fraction.error());
    if (*fraction > 99U || *whole > 100U || (*whole == 100U && *fraction != 0U))
        return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    return *whole * 100U + *fraction;
}

[[nodiscard]] bool is_decimal(const std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](const char character) {
        return character >= '0' && character <= '9';
    });
}

[[nodiscard]] bool is_collected_key(const std::span<const std::string_view> collected_keys,
                                    const std::string_view key) {
    return std::ranges::find(collected_keys, key) != collected_keys.end();
}

} // namespace

std::expected<std::vector<SchemaV2CgroupKeyValue>, CgroupMemoryV2UnavailableSourceCode>
parse_schema_v2_cgroup_key_values(const std::string_view text,
                                  const std::span<const std::string_view> collected_keys) {
    std::vector<SchemaV2CgroupKeyValue> values;
    std::vector<std::string> keys;
    bool saw_entry{};
    std::size_t begin{};
    while (begin < text.size()) {
        const std::size_t end = text.find('\n', begin);
        const std::string_view line = text.substr(begin, end - begin);
        const std::size_t separator = line.find(' ');
        if (separator == std::string_view::npos || separator == 0U ||
            line.find(' ', separator + 1U) != std::string_view::npos)
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
        const std::string_view key = line.substr(0, separator);
        if (!is_decimal(line.substr(separator + 1U)))
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
        saw_entry = true;
        for (const auto &existing : keys)
            if (existing == key)
                return std::unexpected(CgroupMemoryV2UnavailableSourceCode::duplicate_key);
        keys.emplace_back(key);
        if (is_collected_key(collected_keys, key)) {
            const auto value = parse_unsigned(line.substr(separator + 1U));
            if (!value.has_value())
                return std::unexpected(value.error());
            values.push_back({.key = std::string{key}, .value = *value});
        }
        if (end == std::string_view::npos)
            break;
        begin = end + 1U;
    }
    if (!saw_entry)
        return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    return values;
}

std::expected<SchemaV2MemoryLimit, CgroupMemoryV2UnavailableSourceCode>
parse_schema_v2_memory_limit(const std::string_view text, const bool accepts_unlimited) {
    if (text == "max" || text == "max\n") {
        if (!accepts_unlimited)
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
        return SchemaV2MemoryLimit{};
    }
    const auto value =
        parse_unsigned(text.ends_with('\n') ? text.substr(0, text.size() - 1U) : text);
    if (!value.has_value())
        return std::unexpected(value.error());
    return SchemaV2MemoryLimit{.finite_bytes = *value};
}

std::expected<SchemaV2Psi, CgroupMemoryV2UnavailableSourceCode>
parse_schema_v2_memory_pressure(const std::string_view text) {
    std::optional<SchemaV2PsiLine> some;
    std::optional<SchemaV2PsiLine> full;
    std::size_t begin{};
    while (begin < text.size()) {
        const std::size_t end = text.find('\n', begin);
        const std::string_view line = text.substr(begin, end - begin);
        const std::size_t first = line.find(' ');
        if (first == std::string_view::npos)
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
        const std::string_view kind = line.substr(0, first);
        if (kind != "some" && kind != "full")
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
        std::array<std::string_view, 4> fields{};
        std::size_t position = first + 1U;
        for (auto &field : fields) {
            const std::size_t next = line.find(' ', position);
            field = line.substr(position, next - position);
            position = next == std::string_view::npos ? line.size() : next + 1U;
        }
        if (position != line.size())
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
        const auto parse_field = [](std::string_view field, std::string_view key) {
            return field.starts_with(key) ? field.substr(key.size()) : std::string_view{};
        };
        const auto avg10 = parse_centipercent(parse_field(fields[0], "avg10="));
        const auto avg60 = parse_centipercent(parse_field(fields[1], "avg60="));
        const auto avg300 = parse_centipercent(parse_field(fields[2], "avg300="));
        const auto total = parse_unsigned(parse_field(fields[3], "total="));
        if (!avg10)
            return std::unexpected(avg10.error());
        if (!avg60)
            return std::unexpected(avg60.error());
        if (!avg300)
            return std::unexpected(avg300.error());
        if (!total)
            return std::unexpected(total.error());
        const SchemaV2PsiLine parsed{*avg10, *avg60, *avg300, *total};
        auto &destination = kind == "some" ? some : full;
        if (destination.has_value())
            return std::unexpected(CgroupMemoryV2UnavailableSourceCode::duplicate_key);
        destination = parsed;
        if (end == std::string_view::npos)
            break;
        begin = end + 1U;
    }
    if (!some.has_value())
        return std::unexpected(CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    return SchemaV2Psi{.some = *some, .full = full};
}

} // namespace memoptima::linux::detail

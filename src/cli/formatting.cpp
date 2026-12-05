#include "cli/formatting.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <iomanip>
#include <numeric>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace memoptima::cli {
namespace {

constexpr std::uint64_t kBytesPerUnit = 1024;
constexpr std::array<std::string_view, 5> kByteUnitNames{"B", "KiB", "MiB", "GiB", "TiB"};
constexpr std::string_view kHexadecimalDigits{"0123456789ABCDEF"};

struct UnicodeEscapeRange {
    std::uint32_t first;
    std::uint32_t last;
};

// Unicode 16.0.0 ranges that are unsafe or ambiguous in terminal output.
constexpr std::array kUnicodeEscapeRanges{
    UnicodeEscapeRange{0x00A0U, 0x00A0U},     UnicodeEscapeRange{0x00ADU, 0x00ADU},
    UnicodeEscapeRange{0x034FU, 0x034FU},     UnicodeEscapeRange{0x0600U, 0x0605U},
    UnicodeEscapeRange{0x061CU, 0x061CU},     UnicodeEscapeRange{0x06DDU, 0x06DDU},
    UnicodeEscapeRange{0x070FU, 0x070FU},     UnicodeEscapeRange{0x0890U, 0x0891U},
    UnicodeEscapeRange{0x08E2U, 0x08E2U},     UnicodeEscapeRange{0x115FU, 0x1160U},
    UnicodeEscapeRange{0x1680U, 0x1680U},     UnicodeEscapeRange{0x17B4U, 0x17B5U},
    UnicodeEscapeRange{0x180BU, 0x180FU},     UnicodeEscapeRange{0x2000U, 0x200FU},
    UnicodeEscapeRange{0x2028U, 0x202EU},     UnicodeEscapeRange{0x202FU, 0x202FU},
    UnicodeEscapeRange{0x205FU, 0x205FU},     UnicodeEscapeRange{0x2060U, 0x2064U},
    UnicodeEscapeRange{0x2066U, 0x206FU},     UnicodeEscapeRange{0x3000U, 0x3000U},
    UnicodeEscapeRange{0x3164U, 0x3164U},     UnicodeEscapeRange{0xE000U, 0xF8FFU},
    UnicodeEscapeRange{0xFDD0U, 0xFDEFU},     UnicodeEscapeRange{0xFE00U, 0xFE0FU},
    UnicodeEscapeRange{0xFEFFU, 0xFEFFU},     UnicodeEscapeRange{0xFFA0U, 0xFFA0U},
    UnicodeEscapeRange{0xFFF9U, 0xFFFBU},     UnicodeEscapeRange{0x110BDU, 0x110BDU},
    UnicodeEscapeRange{0x110CDU, 0x110CDU},   UnicodeEscapeRange{0x13430U, 0x1343FU},
    UnicodeEscapeRange{0x1BCA0U, 0x1BCA3U},   UnicodeEscapeRange{0x1D173U, 0x1D17AU},
    UnicodeEscapeRange{0xE0001U, 0xE0001U},   UnicodeEscapeRange{0xE0020U, 0xE007FU},
    UnicodeEscapeRange{0xE0100U, 0xE01EFU},   UnicodeEscapeRange{0xF0000U, 0xFFFFDU},
    UnicodeEscapeRange{0x100000U, 0x10FFFDU},
};

struct DecodedUtf8 {
    std::uint32_t code_point;
    std::size_t byte_count;
};

[[nodiscard]] bool is_utf8_continuation_byte(unsigned char value) {
    return (value & 0xC0U) == 0x80U;
}

[[nodiscard]] std::optional<DecodedUtf8> decode_utf8(std::string_view value, std::size_t offset) {
    const auto first = static_cast<unsigned char>(value[offset]);
    if (first <= 0x7FU) {
        return DecodedUtf8{.code_point = first, .byte_count = 1U};
    }

    std::size_t byte_count{};
    std::uint32_t code_point{};
    if (first >= 0xC2U && first <= 0xDFU) {
        byte_count = 2U;
        code_point = first & 0x1FU;
    } else if (first >= 0xE0U && first <= 0xEFU) {
        byte_count = 3U;
        code_point = first & 0x0FU;
    } else if (first >= 0xF0U && first <= 0xF4U) {
        byte_count = 4U;
        code_point = first & 0x07U;
    } else {
        return std::nullopt;
    }
    if (value.size() - offset < byte_count) {
        return std::nullopt;
    }
    for (std::size_t index{1U}; index < byte_count; ++index) {
        const auto next = static_cast<unsigned char>(value[offset + index]);
        if (!is_utf8_continuation_byte(next)) {
            return std::nullopt;
        }
        code_point = (code_point << 6U) | (next & 0x3FU);
    }

    const bool overlong = (byte_count == 2U && code_point < 0x80U) ||
                          (byte_count == 3U && code_point < 0x800U) ||
                          (byte_count == 4U && code_point < 0x10000U);
    const bool surrogate = code_point >= 0xD800U && code_point <= 0xDFFFU;
    if (overlong || surrogate || code_point > 0x10FFFFU) {
        return std::nullopt;
    }
    return DecodedUtf8{.code_point = code_point, .byte_count = byte_count};
}

[[nodiscard]] bool requires_unicode_escape(std::uint32_t code_point) {
    if ((code_point >= 0x80U && code_point <= 0x9FU) ||
        (code_point >= 0xFDD0U && code_point <= 0xFDEFU) || ((code_point & 0xFFFFU) >= 0xFFFEU)) {
        return true;
    }

    const auto range =
        std::lower_bound(kUnicodeEscapeRanges.begin(), kUnicodeEscapeRanges.end(), code_point,
                         [](const UnicodeEscapeRange &candidate, const std::uint32_t value) {
                             return candidate.last < value;
                         });
    return range != kUnicodeEscapeRanges.end() && range->first <= code_point;
}

void append_byte_escape(std::string &output, unsigned char byte) {
    output += "\\x";
    output += kHexadecimalDigits[byte >> 4U];
    output += kHexadecimalDigits[byte & 0x0FU];
}

[[nodiscard]] std::size_t common_prefix_length(std::string_view left, std::string_view right) {
    const auto maximum_length = std::min(left.size(), right.size());
    std::size_t length{};
    while (length < maximum_length && left[length] == right[length])
        ++length;
    return length;
}

} // namespace

std::string format_bytes(std::uint64_t bytes) {
    if (bytes == 0)
        return "0 B";

    double display_value = static_cast<double>(bytes);
    std::size_t unit_index{};
    while (display_value >= static_cast<double>(kBytesPerUnit) &&
           unit_index + 1 < kByteUnitNames.size()) {
        display_value /= static_cast<double>(kBytesPerUnit);
        ++unit_index;
    }
    return std::format("{:.2f} {}", display_value, kByteUnitNames[unit_index]);
}

std::string format_percentage(double value, std::size_t decimal_places) {
    return std::format("{:.{}f}%", value, decimal_places);
}

std::string format_duration(std::uint64_t microseconds) {
    if (microseconds < 1000)
        return std::format("{} µs", microseconds);

    const double milliseconds = static_cast<double>(microseconds) / 1000.0;
    return milliseconds < 1000.0 ? std::format("{:.2f} ms", milliseconds)
                                 : std::format("{:.2f} s", milliseconds / 1000.0);
}

std::string format_operational_duration(std::chrono::milliseconds duration) {
    using namespace std::chrono;

    if (duration < seconds{1})
        return "< 1s";

    const auto total_seconds = static_cast<std::uint64_t>(duration_cast<seconds>(duration).count());
    constexpr std::uint64_t kSecondsPerMinute = 60;
    constexpr std::uint64_t kSecondsPerHour = 60 * kSecondsPerMinute;
    constexpr std::uint64_t kSecondsPerDay = 24 * kSecondsPerHour;

    if (total_seconds < kSecondsPerMinute)
        return std::format("{}s", total_seconds);

    const auto minutes = total_seconds / kSecondsPerMinute;
    const auto seconds = total_seconds % kSecondsPerMinute;
    if (total_seconds < kSecondsPerHour)
        return std::format("{}m {:02d}s", minutes, seconds);

    const auto hours = total_seconds / kSecondsPerHour;
    const auto remaining_minutes = (total_seconds % kSecondsPerHour) / kSecondsPerMinute;
    if (total_seconds < kSecondsPerDay)
        return std::format("{}h {:02d}m", hours, remaining_minutes);

    const auto days = total_seconds / kSecondsPerDay;
    const auto remaining_hours = (total_seconds % kSecondsPerDay) / kSecondsPerHour;
    return std::format("{}d {:02d}h", days, remaining_hours);
}

std::expected<std::string, UtcTimestampFormatError>
format_scan_observation_window(ScanObservationWindow window) {
    const auto started_at_text =
        format_utc_timestamp(window.started_at, UtcTimestampPrecision::seconds);
    if (!started_at_text.has_value())
        return std::unexpected(started_at_text.error());
    const auto completed_at_text =
        format_utc_timestamp(window.completed_at, UtcTimestampPrecision::seconds);
    if (!completed_at_text.has_value())
        return std::unexpected(completed_at_text.error());

    if (*started_at_text == *completed_at_text) {
        return std::format("Observed at:  {} (during a scan of all supported containers)",
                           *started_at_text);
    }
    return std::format("Observed between:  {} and {} (during a scan of all supported containers)",
                       *started_at_text, *completed_at_text);
}

std::string escape_terminal_text(std::string_view value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (std::size_t offset{}; offset < value.size();) {
        const auto character = value[offset];
        switch (character) {
        case '\\':
            escaped += "\\\\";
            ++offset;
            break;
        case '\n':
            escaped += "\\n";
            ++offset;
            break;
        case '\r':
            escaped += "\\r";
            ++offset;
            break;
        case '\t':
            escaped += "\\t";
            ++offset;
            break;
        default: {
            const auto byte = static_cast<unsigned char>(character);
            if (byte <= 0x1FU || byte == 0x7FU) {
                append_byte_escape(escaped, byte);
                ++offset;
            } else {
                const auto decoded = decode_utf8(value, offset);
                if (!decoded.has_value()) {
                    append_byte_escape(escaped, byte);
                    ++offset;
                } else if (requires_unicode_escape(decoded->code_point)) {
                    escaped += std::format("\\u{{{:X}}}", decoded->code_point);
                    offset += decoded->byte_count;
                } else {
                    escaped.append(value.substr(offset, decoded->byte_count));
                    offset += decoded->byte_count;
                }
            }
            break;
        }
        }
    }
    return escaped;
}

std::string render_table(const std::span<const TableColumn> columns,
                         const std::vector<std::vector<std::string>> &rows) {
    for (const auto &row : rows) {
        if (row.size() != columns.size())
            throw std::logic_error{"Every table row must have the same size as the headers."};
    }

    std::vector<std::size_t> widths;
    widths.reserve(columns.size());
    for (const auto &column : columns)
        widths.push_back(column.header.size());
    for (const auto &row : rows)
        for (std::size_t index{}; index < row.size(); ++index)
            widths[index] = std::max(widths[index], row[index].size());

    const auto append_cells = [&columns, &widths](std::ostringstream &output, const auto &cell_at) {
        for (std::size_t index{}; index < columns.size(); ++index) {
            // The last cell never receives padding, preserving the no-trailing-whitespace contract.
            if (index + 1U == columns.size()) {
                output << cell_at(index) << '\n';
                return;
            }
            output << (columns[index].alignment == TableColumnAlignment::right ? std::right
                                                                               : std::left)
                   << std::setw(static_cast<int>(widths[index])) << cell_at(index) << "  ";
        }
    };

    std::ostringstream output;
    append_cells(output, [&columns](const std::size_t index) { return columns[index].header; });
    for (const auto &row : rows)
        append_cells(output,
                     [&row](const std::size_t index) -> std::string_view { return row[index]; });
    return std::move(output).str();
}

std::vector<std::size_t> unique_identifier_prefix_widths(std::span<const std::string> identifiers,
                                                         std::size_t minimum_width) {
    std::vector<std::size_t> widths;
    widths.reserve(identifiers.size());
    for (const auto &identifier : identifiers)
        widths.push_back(std::min(minimum_width, identifier.size()));

    std::vector<std::size_t> order(identifiers.size());
    std::iota(order.begin(), order.end(), 0U);
    std::ranges::sort(order, [&identifiers](const std::size_t left, const std::size_t right) {
        return identifiers[left] < identifiers[right];
    });

    for (std::size_t group_begin{}; group_begin < order.size();) {
        std::size_t group_end = group_begin + 1U;
        while (group_end < order.size() &&
               identifiers[order[group_begin]] == identifiers[order[group_end]])
            ++group_end;

        std::size_t width = widths[order[group_begin]];
        if (group_begin != 0U) {
            width = std::max(width, common_prefix_length(identifiers[order[group_begin]],
                                                         identifiers[order[group_begin - 1U]]) +
                                        1U);
        }
        if (group_end < order.size()) {
            width = std::max(width, common_prefix_length(identifiers[order[group_begin]],
                                                         identifiers[order[group_end]]) +
                                        1U);
        }
        width = std::min(width, identifiers[order[group_begin]].size());
        for (std::size_t index{group_begin}; index < group_end; ++index)
            widths[order[index]] = width;
        group_begin = group_end;
    }
    return widths;
}

} // namespace memoptima::cli

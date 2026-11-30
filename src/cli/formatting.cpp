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
    return (code_point >= 0x80U && code_point <= 0x9FU) || code_point == 0x61CU ||
           (code_point >= 0x200BU && code_point <= 0x200DU) || code_point == 0x200EU ||
           code_point == 0x200FU || (code_point >= 0x2028U && code_point <= 0x202EU) ||
           code_point == 0x2060U || (code_point >= 0x2066U && code_point <= 0x2069U) ||
           code_point == 0xFEFFU;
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
format_scan_observation_window(const std::chrono::system_clock::time_point started_at,
                               const std::chrono::system_clock::time_point completed_at) {
    const auto started_at_text = format_utc_timestamp(started_at, UtcTimestampPrecision::seconds);
    if (!started_at_text.has_value())
        return std::unexpected(started_at_text.error());
    const auto completed_at_text =
        format_utc_timestamp(completed_at, UtcTimestampPrecision::seconds);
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

std::string render_table(const std::vector<std::string> &headers,
                         const std::vector<TableColumnAlignment> &alignments,
                         const std::vector<std::vector<std::string>> &rows) {
    if (headers.size() != alignments.size())
        throw std::logic_error{"Table headers and alignments must have the same size."};
    for (const auto &row : rows) {
        if (row.size() != headers.size())
            throw std::logic_error{"Every table row must have the same size as the headers."};
    }

    std::vector<std::size_t> widths;
    widths.reserve(headers.size());
    for (const auto &header : headers)
        widths.push_back(header.size());
    for (const auto &row : rows)
        for (std::size_t index{}; index < row.size(); ++index)
            widths[index] = std::max(widths[index], row[index].size());

    const auto append_row = [&headers, &alignments, &widths](std::ostringstream &output,
                                                             const auto &row) {
        for (std::size_t index{}; index < headers.size(); ++index) {
            // The last cell never receives padding, preserving the no-trailing-whitespace contract.
            if (index + 1U == headers.size()) {
                output << row[index] << '\n';
                return;
            }
            output << (alignments[index] == TableColumnAlignment::right ? std::right : std::left)
                   << std::setw(static_cast<int>(widths[index])) << row[index] << "  ";
        }
    };

    std::ostringstream output;
    append_row(output, headers);
    for (const auto &row : rows)
        append_row(output, row);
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

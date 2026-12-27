#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace memoptima::cli::detail {
struct DecodedUtf8 {
    std::uint32_t code_point;
    std::size_t byte_count;
};

[[nodiscard]] constexpr bool is_utf8_continuation_byte(unsigned char value) {
    return (value & 0xC0U) == 0x80U;
}

[[nodiscard]] constexpr std::optional<DecodedUtf8> decode_utf8(std::string_view value,
                                                               std::size_t offset) noexcept {
    if (offset >= value.size()) {
        return std::nullopt;
    }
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

} // namespace memoptima::cli::detail

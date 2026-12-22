#include "linux/cgroup_v2/mountinfo_parser.hpp"
#include "linux/text_utils.hpp"

#include <memoptima/sampling/output_contract.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace memoptima::linux::detail {
namespace {

[[nodiscard]] MountInfoParseError make_error(MountInfoParseErrorCode code,
                                             std::string_view detail) {
    return {
        .code = code,
        .detail = std::string{detail},
    };
}

[[nodiscard]] std::vector<std::string_view> split_ascii_whitespace(std::string_view text) {
    std::vector<std::string_view> fields;
    std::size_t position{};

    while (position < text.size()) {
        while (position < text.size() && is_ascii_whitespace(text[position])) {
            ++position;
        }

        const std::size_t field_start = position;
        while (position < text.size() && !is_ascii_whitespace(text[position])) {
            ++position;
        }

        if (field_start != position) {
            fields.push_back(text.substr(field_start, position - field_start));
        }
    }

    return fields;
}

[[nodiscard]] bool is_octal_digit(char character) noexcept {
    return character >= '0' && character <= '7';
}

[[nodiscard]] std::expected<std::string, MountInfoParseError>
decode_mountinfo_path(std::string_view encoded_path) {
    // Kernel mountinfo escapes spaces and other bytes as three octal digits, not C-style escapes.
    std::string decoded_path;
    decoded_path.reserve(encoded_path.size());

    for (std::size_t position{}; position < encoded_path.size(); ++position) {
        if (encoded_path[position] != '\\') {
            decoded_path.push_back(encoded_path[position]);
            continue;
        }

        if (position + 3 >= encoded_path.size() || !is_octal_digit(encoded_path[position + 1]) ||
            !is_octal_digit(encoded_path[position + 2]) ||
            !is_octal_digit(encoded_path[position + 3])) {
            return std::unexpected(make_error(MountInfoParseErrorCode::invalid_escape_sequence,
                                              "Mount point contains an invalid escape sequence."));
        }

        const unsigned char decoded_character = static_cast<unsigned char>(
            ((encoded_path[position + 1] - '0') << 6U) |
            ((encoded_path[position + 2] - '0') << 3U) | (encoded_path[position + 3] - '0'));
        decoded_path.push_back(static_cast<char>(decoded_character));
        position += 3;
    }

    return decoded_path;
}

[[nodiscard]] bool is_utf8_continuation_byte(unsigned char value) noexcept {
    return (value & 0xC0U) == 0x80U;
}

[[nodiscard]] bool is_valid_utf8(std::string_view text) noexcept {
    for (std::size_t position{}; position < text.size();) {
        const unsigned char first = static_cast<unsigned char>(text[position]);
        if (first < 0x80U) {
            ++position;
            continue;
        }

        const std::size_t byte_count = first >= 0xC2U && first <= 0xDFU   ? 2U
                                       : first >= 0xE0U && first <= 0xEFU ? 3U
                                       : first >= 0xF0U && first <= 0xF4U ? 4U
                                                                          : 0U;
        if (byte_count == 0U || position + byte_count > text.size()) {
            return false;
        }
        for (std::size_t index{1U}; index < byte_count; ++index) {
            if (!is_utf8_continuation_byte(static_cast<unsigned char>(text[position + index]))) {
                return false;
            }
        }

        const unsigned char second = static_cast<unsigned char>(text[position + 1U]);
        if ((first == 0xE0U && second < 0xA0U) || (first == 0xEDU && second > 0x9FU) ||
            (first == 0xF0U && second < 0x90U) || (first == 0xF4U && second > 0x8FU)) {
            return false;
        }
        position += byte_count;
    }
    return true;
}

[[nodiscard]] std::size_t json_escaped_byte_count(std::string_view text) noexcept {
    std::size_t count{};
    for (const unsigned char character : text) {
        count += character < 0x20U ? 6U : (character == '"' || character == '\\') ? 2U : 1U;
    }
    return count;
}

[[nodiscard]] std::expected<void, MountInfoParseError>
validate_cgroup_v2_mount_point(std::string_view mount_point) {
    constexpr std::string_view longest_relative_systemd_container_path{
        "system.slice/"
        "docker-0000000000000000000000000000000000000000000000000000000000000000.scope"};
    if (!is_valid_utf8(mount_point)) {
        return std::unexpected(make_error(MountInfoParseErrorCode::invalid_format,
                                          "Cgroup v2 mount point is not valid UTF-8."));
    }
    if (mount_point.size() > sampling::kSamplingMaximumCgroupRootBytes) {
        return std::unexpected(
            make_error(MountInfoParseErrorCode::invalid_format,
                       "Cgroup v2 mount point exceeds the 274-byte evidence-output limit."));
    }

    const std::size_t separator_bytes = mount_point.ends_with('/') ? 0U : 1U;
    const std::size_t escaped_path_bytes = json_escaped_byte_count(mount_point) + separator_bytes +
                                           longest_relative_systemd_container_path.size();
    if (escaped_path_bytes > sampling::kSamplingMaximumSerializedCgroupPathBytes) {
        return std::unexpected(make_error(
            MountInfoParseErrorCode::invalid_format,
            "Cgroup v2 mount point makes a Docker cgroup path exceed the 365-byte limit."));
    }
    return {};
}

} // namespace

std::expected<std::filesystem::path, MountInfoParseError>
parse_cgroup_v2_mount_point(std::string_view text) {
    std::vector<std::filesystem::path> cgroup_v2_roots;
    std::size_t line_start{};

    while (line_start < text.size()) {
        const std::size_t line_end = text.find('\n', line_start);
        const std::string_view line = text.substr(line_start, line_end - line_start);
        const std::size_t separator = line.find(" - ");

        if (separator == std::string_view::npos) {
            return std::unexpected(make_error(MountInfoParseErrorCode::invalid_format,
                                              "Mount information line is missing the separator."));
        }

        const std::vector<std::string_view> left_fields =
            split_ascii_whitespace(line.substr(0, separator));
        const auto right = line.substr(separator + 3);
        const auto right_fields = split_ascii_whitespace(right);

        // Splitting loses the empty source in e.g. "tmpfs  rw". Check the original
        // delimiters so a truncated record or a cgroup2 mount cannot use this exception.
        const bool unrelated_empty_source =
            right_fields.size() == 2 && right_fields[0] != "cgroup2" &&
            right.starts_with(right_fields[0]) && right.substr(right_fields[0].size(), 2) == "  " &&
            right.substr(right_fields[0].size() + 2) == right_fields[1];
        if (left_fields.size() < 6 || (right_fields.size() < 3 && !unrelated_empty_source)) {
            return std::unexpected(make_error(MountInfoParseErrorCode::invalid_format,
                                              "Mount information line has too few fields."));
        }

        // Only the unified hierarchy root is usable; cgroup2 bind mounts are deliberately ignored.
        if (right_fields[0] == "cgroup2" && left_fields[3] == "/") {
            const auto mount_point = decode_mountinfo_path(left_fields[4]);
            if (!mount_point.has_value()) {
                return std::unexpected(mount_point.error());
            }
            const auto validation = validate_cgroup_v2_mount_point(*mount_point);
            if (!validation.has_value()) {
                return std::unexpected(validation.error());
            }

            cgroup_v2_roots.emplace_back(*mount_point);
        }

        if (line_end == std::string_view::npos) {
            break;
        }

        line_start = line_end + 1;
    }

    if (cgroup_v2_roots.empty()) {
        return std::unexpected(make_error(MountInfoParseErrorCode::cgroup_v2_not_found,
                                          "No unified cgroup v2 root mount was found."));
    }

    if (cgroup_v2_roots.size() != 1) {
        return std::unexpected(make_error(MountInfoParseErrorCode::ambiguous_cgroup_v2_mount,
                                          "More than one unified cgroup v2 root mount was found."));
    }

    return cgroup_v2_roots.front();
}

} // namespace memoptima::linux::detail

#include "cli/formatting.hpp"
#include "test_unicode_terminal_policy.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace memoptima::cli {
namespace {

TEST(Formatting, FormatsBytesAtUnitBoundaries) {
    EXPECT_EQ(format_bytes(0), "0 B");
    EXPECT_EQ(format_bytes(1023), "1023.00 B");
    EXPECT_EQ(format_bytes(1024), "1.00 KiB");
    EXPECT_EQ(format_bytes(1024ULL * 1024ULL), "1.00 MiB");
}

TEST(Formatting, FormatsPercentagesWithRequestedPrecision) {
    EXPECT_EQ(format_percentage(12.34, 1), "12.3%");
    EXPECT_EQ(format_percentage(12.34, 2), "12.34%");
}

TEST(Formatting, FormatsPressureDurationsWithStableUnits) {
    EXPECT_EQ(format_duration(999), "999 µs");
    EXPECT_EQ(format_duration(1000), "1.00 ms");
    EXPECT_EQ(format_duration(1000000), "1.00 s");
}

TEST(Formatting, FormatsOperationalDurationsAtUnitBoundaries) {
    using namespace std::chrono_literals;

    EXPECT_EQ(format_operational_duration(0ms), "< 1s");
    EXPECT_EQ(format_operational_duration(999ms), "< 1s");
    EXPECT_EQ(format_operational_duration(1s), "1s");
    EXPECT_EQ(format_operational_duration(59s + 999ms), "59s");
    EXPECT_EQ(format_operational_duration(60s), "1m 00s");
    EXPECT_EQ(format_operational_duration(60s + 999ms), "1m 00s");
    EXPECT_EQ(format_operational_duration(59min + 59s + 999ms), "59m 59s");
    EXPECT_EQ(format_operational_duration(1h), "1h 00m");
    EXPECT_EQ(format_operational_duration(1h + 59s + 999ms), "1h 00m");
    EXPECT_EQ(format_operational_duration(23h + 59min + 59s + 999ms), "23h 59m");
    EXPECT_EQ(format_operational_duration(24h), "1d 00h");
    EXPECT_EQ(format_operational_duration(3 * 24h + 4h + 59min + 999ms), "3d 04h");
}

TEST(Formatting, FormatsOneScanTimestampWhenItHasSecondPrecision) {
    using namespace std::chrono;
    const sys_time<milliseconds> started_at{sys_days{2026y / November / 29} + 10h + 15min + 2s +
                                            100ms};
    const auto result = format_scan_observation_window(
        {.started_at = started_at, .completed_at = started_at + 800ms});

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, "Observed at:  2026-11-29T10:15:02Z (during a scan of all supported "
                       "containers)");
}

TEST(Formatting, FormatsAWindowWhenTheScanCrossesASecondBoundary) {
    using namespace std::chrono;
    const sys_time<milliseconds> started_at{sys_days{2026y / November / 29} + 10h + 15min + 2s +
                                            900ms};
    const auto result = format_scan_observation_window(
        {.started_at = started_at, .completed_at = started_at + 200ms});

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, "Observed between:  2026-11-29T10:15:02Z and 2026-11-29T10:15:03Z "
                       "(during a scan of all supported containers)");
}

TEST(Formatting, PreservesPrintableTerminalText) {
    EXPECT_EQ(escape_terminal_text("/docker/service-1_healthy"), "/docker/service-1_healthy");
}

TEST(Formatting, EscapesNamedTerminalControlsAndBackslashes) {
    EXPECT_EQ(escape_terminal_text("left\\right\nrow\rcolumn\tindent"),
              "left\\\\right\\nrow\\rcolumn\\tindent");
}

TEST(Formatting, EscapesOtherAsciiControlsWithUppercaseHexadecimal) {
    std::string input;
    input += '\0';
    input += '\x01';
    input += '\x1B';
    input += '[';
    input += '3';
    input += '1';
    input += 'm';
    input += '\x7F';

    EXPECT_EQ(escape_terminal_text(input), "\\x00\\x01\\x1B[31m\\x7F");
}

TEST(Formatting, EscapesUnicodeControlsAndPreservesPrintableUnicode) {
    const std::string input = "before" + std::string{"\xC2\x9B"} + std::string{"\xE2\x80\xAE"} +
                              std::string{"\xE2\x80\x8B"} + std::string{"\xE2\x80\xA8"} + " café";

    EXPECT_EQ(escape_terminal_text(input), "before\\u{9B}\\u{202E}\\u{200B}\\u{2028} café");
}

TEST(Formatting, ImplementsTheIndependentUnicodeTerminalPolicyForEveryScalarValue) {
    for (std::uint32_t code_point{}; code_point <= 0x10FFFFU; ++code_point) {
        if (code_point >= 0xD800U && code_point <= 0xDFFFU)
            continue;

        std::string input;
        if (code_point <= 0x7FU) {
            input.push_back(static_cast<char>(code_point));
        } else if (code_point <= 0x7FFU) {
            input.push_back(static_cast<char>(0xC0U | (code_point >> 6U)));
            input.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        } else if (code_point <= 0xFFFFU) {
            input.push_back(static_cast<char>(0xE0U | (code_point >> 12U)));
            input.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
            input.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        } else {
            input.push_back(static_cast<char>(0xF0U | (code_point >> 18U)));
            input.push_back(static_cast<char>(0x80U | ((code_point >> 12U) & 0x3FU)));
            input.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
            input.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
        }

        std::string expected = input;
        if (code_point == static_cast<std::uint32_t>('\\')) {
            expected = "\\\\";
        } else if (code_point == static_cast<std::uint32_t>('\n')) {
            expected = "\\n";
        } else if (code_point == static_cast<std::uint32_t>('\r')) {
            expected = "\\r";
        } else if (code_point == static_cast<std::uint32_t>('\t')) {
            expected = "\\t";
        } else if (code_point <= 0x1FU || code_point == 0x7FU) {
            expected = std::format("\\x{:02X}", code_point);
        } else if (test::unicode_terminal_policy::requires_unicode_escape(code_point)) {
            expected = std::format("\\u{{{:X}}}", code_point);
        }

        EXPECT_EQ(escape_terminal_text(input), expected) << std::format("U+{:04X}", code_point);
    }
}

TEST(Formatting, EscapesEachInvalidUtf8ByteIndividually) {
    std::string input;
    input.push_back(static_cast<char>(0xC2U));
    input += 'A';
    input.push_back(static_cast<char>(0xE2U));
    input += '(';
    input.push_back(static_cast<char>(0xA1U));

    EXPECT_EQ(escape_terminal_text(input), "\\xC2A\\xE2(\\xA1");
}

TEST(Formatting, RendersAlignedTablesWithoutTrailingWhitespace) {
    constexpr std::array columns{
        TableColumn{"LEFT", TableColumnAlignment::left},
        TableColumn{"N", TableColumnAlignment::right},
        TableColumn{"LAST", TableColumnAlignment::left},
    };
    const std::vector<std::vector<std::string>> rows{{"a", "1000", "x"}, {"long", "7", "value"}};

    EXPECT_EQ(render_table(columns, rows), "LEFT     N  LAST\na     1000  x\nlong     7  value\n");
}

TEST(Formatting, NeverPadsTheFinalTableColumn) {
    constexpr std::array right_aligned_columns{
        TableColumn{"L", TableColumnAlignment::left},
        TableColumn{"R", TableColumnAlignment::right},
    };
    constexpr std::array left_aligned_columns{
        TableColumn{"L", TableColumnAlignment::left},
        TableColumn{"R", TableColumnAlignment::left},
    };
    const std::vector<std::vector<std::string>> rows{{"x", "100"}};

    EXPECT_EQ(render_table(right_aligned_columns, rows), "L  R\nx  100\n");
    EXPECT_EQ(render_table(left_aligned_columns, rows), "L  R\nx  100\n");
}

TEST(Formatting, RendersOnlyHeadersForAnEmptyTable) {
    constexpr std::array columns{
        TableColumn{"ONE", TableColumnAlignment::left},
        TableColumn{"TWO", TableColumnAlignment::right},
    };
    EXPECT_EQ(render_table(columns, {}), "ONE  TWO\n");
}

TEST(Formatting, RejectsRowsWithTheWrongNumberOfCells) {
    constexpr std::array columns{
        TableColumn{"ONE", TableColumnAlignment::left},
        TableColumn{"TWO", TableColumnAlignment::right},
    };
    EXPECT_THROW(static_cast<void>(render_table(columns, {{"value"}})), std::logic_error);
}

TEST(Formatting, KeepsRepeatedIdentifiersAtTheMinimumPrefixWidth) {
    const std::vector<std::string> identifiers{"aaaaaaaaaaaa1111", "aaaaaaaaaaaa1111",
                                               "bbbbbbbbbbbb2222", "aaaaaaaaaaaa1111"};

    EXPECT_EQ(unique_identifier_prefix_widths(identifiers),
              (std::vector<std::size_t>{12U, 12U, 12U, 12U}));
}

TEST(Formatting, ExpandsIdentifierPrefixesOnlyPastTheSharedPrefix) {
    const std::vector<std::string> identifiers{"aaaaaaaaaaaaaaaaaaaa1", "aaaaaaaaaaaaaaaaaaaa2",
                                               "short"};

    EXPECT_EQ(unique_identifier_prefix_widths(identifiers),
              (std::vector<std::size_t>{21U, 21U, 5U}));
}

TEST(Formatting, UsesTheMinimumWidthForOneLongIdentifier) {
    const std::vector<std::string> identifiers{"abcdefghijklmnop"};

    EXPECT_EQ(unique_identifier_prefix_widths(identifiers), (std::vector<std::size_t>{12U}));
}

} // namespace
} // namespace memoptima::cli

#include "test_unicode_terminal_policy.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace memoptima::test {
namespace {

TEST(UnicodeTerminalPolicy, ExpandsPrivateUseRangesFromUnicodeDataFirstAndLastRecords) {
    std::uint64_t private_use_count{};
    for (const auto &range : unicode_terminal_policy::kRanges) {
        if (range.category == unicode_terminal_policy::GeneralCategory::co) {
            private_use_count += static_cast<std::uint64_t>(range.last) - range.first + 1U;
        }
    }

    EXPECT_EQ(private_use_count, 137'468U);
}

TEST(UnicodeTerminalPolicy, RetainsTheIntentionalUnassignedGapAfterInvisiblePlus) {
    bool includes_invisible_plus{};
    bool includes_unassigned_gap{};
    for (const auto &range : unicode_terminal_policy::kRanges) {
        includes_invisible_plus =
            includes_invisible_plus || (range.first <= 0x2064U && range.last >= 0x2064U);
        includes_unassigned_gap =
            includes_unassigned_gap || (range.first <= 0x2065U && range.last >= 0x2065U);
    }

    EXPECT_TRUE(includes_invisible_plus);
    EXPECT_FALSE(includes_unassigned_gap);
}

TEST(UnicodeTerminalPolicy, CombinesDerivedRangesWithExplicitAndFormulaBasedRules) {
    EXPECT_TRUE(unicode_terminal_policy::requires_unicode_escape(0x00A0U));
    EXPECT_TRUE(unicode_terminal_policy::requires_unicode_escape(0x2061U));
    EXPECT_TRUE(unicode_terminal_policy::requires_unicode_escape(0xE0041U));
    EXPECT_TRUE(unicode_terminal_policy::requires_unicode_escape(0x034FU));
    EXPECT_TRUE(unicode_terminal_policy::requires_unicode_escape(0x10FFFFU));

    EXPECT_FALSE(unicode_terminal_policy::requires_unicode_escape(0x0020U));
    EXPECT_FALSE(unicode_terminal_policy::requires_unicode_escape(0x2065U));
    EXPECT_FALSE(unicode_terminal_policy::requires_unicode_escape(0x0301U));
}

TEST(UnicodeTerminalPolicy, ProducesSortedNonOverlappingRanges) {
    ASSERT_FALSE(unicode_terminal_policy::kRanges.empty());
    for (std::size_t index{1U}; index < unicode_terminal_policy::kRanges.size(); ++index) {
        const auto &previous = unicode_terminal_policy::kRanges[index - 1U];
        const auto &current = unicode_terminal_policy::kRanges[index];
        EXPECT_LT(previous.last, current.first);
    }
}

TEST(UnicodeTerminalPolicy, ProducesSortedExplicitInvisibleRanges) {
    ASSERT_FALSE(unicode_terminal_policy::kExplicitInvisibleRanges.empty());
    for (std::size_t index{1U}; index < unicode_terminal_policy::kExplicitInvisibleRanges.size();
         ++index) {
        const auto &previous = unicode_terminal_policy::kExplicitInvisibleRanges[index - 1U];
        const auto &current = unicode_terminal_policy::kExplicitInvisibleRanges[index];
        EXPECT_LT(previous.last, current.first);
    }
}

} // namespace
} // namespace memoptima::test

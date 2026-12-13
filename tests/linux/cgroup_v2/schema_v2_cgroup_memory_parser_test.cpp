#include "linux/cgroup_v2/schema_v2_cgroup_memory_parser.hpp"

#include <array>

#include <gtest/gtest.h>

namespace memoptima::linux::detail {
namespace {

TEST(SchemaV2CgroupMemoryParser, ParsesAndRejectsDuplicateKeyValueEntries) {
    constexpr std::array<std::string_view, 2> collected_keys{"low", "oom_group_kill"};
    const auto valid =
        parse_schema_v2_cgroup_key_values("low 1\noom_group_kill 2\n", collected_keys);
    const auto duplicate = parse_schema_v2_cgroup_key_values("low 1\nlow 2\n", collected_keys);
    ASSERT_TRUE(valid.has_value());
    ASSERT_EQ(valid->size(), 2U);
    EXPECT_EQ(valid->at(1).key, "oom_group_kill");
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), CgroupMemoryV2UnavailableSourceCode::duplicate_key);
}

TEST(SchemaV2CgroupMemoryParser, ChecksAllSyntaxButOnlyParsesCollectedValues) {
    constexpr std::array<std::string_view, 1> collected_keys{"current"};
    const auto ignored_overflow = parse_schema_v2_cgroup_key_values(
        "current 1\nfuture_kernel_key 18446744073709551616\n", collected_keys);
    const auto no_collected_keys =
        parse_schema_v2_cgroup_key_values("future_kernel_key 1\n", collected_keys);
    const auto collected_overflow =
        parse_schema_v2_cgroup_key_values("current 18446744073709551616\n", collected_keys);
    const auto malformed_unknown =
        parse_schema_v2_cgroup_key_values("current 1\nfuture_kernel_key none\n", collected_keys);
    const auto duplicate_unknown = parse_schema_v2_cgroup_key_values(
        "current 1\nfuture_kernel_key 1\nfuture_kernel_key 2\n", collected_keys);

    ASSERT_TRUE(ignored_overflow.has_value());
    ASSERT_EQ(ignored_overflow->size(), 1U);
    EXPECT_EQ(ignored_overflow->front().value, 1U);
    ASSERT_TRUE(no_collected_keys.has_value());
    EXPECT_TRUE(no_collected_keys->empty());
    ASSERT_FALSE(collected_overflow.has_value());
    EXPECT_EQ(collected_overflow.error(), CgroupMemoryV2UnavailableSourceCode::numeric_overflow);
    ASSERT_FALSE(malformed_unknown.has_value());
    EXPECT_EQ(malformed_unknown.error(), CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    ASSERT_FALSE(duplicate_unknown.has_value());
    EXPECT_EQ(duplicate_unknown.error(), CgroupMemoryV2UnavailableSourceCode::duplicate_key);
}

TEST(SchemaV2CgroupMemoryParser, ParsesIntegralPsiAndAllowsMissingFull) {
    const auto valid =
        parse_schema_v2_memory_pressure("some avg10=100.00 avg60=0.29 avg300=1.00 total=4\n");
    const auto out_of_range =
        parse_schema_v2_memory_pressure("some avg10=100.01 avg60=0.29 avg300=1.00 total=4\n");
    const auto unknown_type =
        parse_schema_v2_memory_pressure("future avg10=0.00 avg60=0.00 avg300=0.00 total=4\n");
    const auto overflowing_total = parse_schema_v2_memory_pressure(
        "some avg10=0.00 avg60=0.00 avg300=0.00 total=18446744073709551616\n");
    ASSERT_TRUE(valid.has_value());
    EXPECT_EQ(valid->some.avg60_centipercent, 29U);
    EXPECT_FALSE(valid->full.has_value());
    ASSERT_FALSE(out_of_range.has_value());
    EXPECT_EQ(out_of_range.error(), CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    ASSERT_FALSE(unknown_type.has_value());
    EXPECT_EQ(unknown_type.error(), CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    ASSERT_FALSE(overflowing_total.has_value());
    EXPECT_EQ(overflowing_total.error(), CgroupMemoryV2UnavailableSourceCode::numeric_overflow);
}

TEST(SchemaV2CgroupMemoryParser, AcceptsUnlimitedOnlyForConfiguredLimitSources) {
    const auto unlimited = parse_schema_v2_memory_limit("max\n", true);
    const auto finite = parse_schema_v2_memory_limit("4096\n", true);
    const auto peak = parse_schema_v2_memory_limit("max\n", false);
    ASSERT_TRUE(unlimited.has_value());
    EXPECT_FALSE(unlimited->finite_bytes.has_value());
    ASSERT_TRUE(finite.has_value());
    EXPECT_EQ(finite->finite_bytes, 4096U);
    ASSERT_FALSE(peak.has_value());
    EXPECT_EQ(peak.error(), CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
}

} // namespace
} // namespace memoptima::linux::detail

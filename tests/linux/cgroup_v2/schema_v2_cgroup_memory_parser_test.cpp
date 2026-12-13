#include "linux/cgroup_v2/schema_v2_cgroup_memory_parser.hpp"

#include <gtest/gtest.h>

namespace memoptima::linux::detail {
namespace {

TEST(SchemaV2CgroupMemoryParser, ParsesAndRejectsDuplicateKeyValueEntries) {
    const auto valid = parse_schema_v2_cgroup_key_values("low 1\noom_group_kill 2\n");
    const auto duplicate = parse_schema_v2_cgroup_key_values("low 1\nlow 2\n");
    ASSERT_TRUE(valid.has_value());
    ASSERT_EQ(valid->size(), 2U);
    EXPECT_EQ(valid->at(1).key, "oom_group_kill");
    ASSERT_FALSE(duplicate.has_value());
    EXPECT_EQ(duplicate.error(), CgroupMemoryV2UnavailableSourceCode::duplicate_key);
}

TEST(SchemaV2CgroupMemoryParser, ParsesIntegralPsiAndAllowsMissingFull) {
    const auto valid =
        parse_schema_v2_memory_pressure("some avg10=100.00 avg60=0.29 avg300=1.00 total=4\n");
    const auto out_of_range =
        parse_schema_v2_memory_pressure("some avg10=100.01 avg60=0.29 avg300=1.00 total=4\n");
    ASSERT_TRUE(valid.has_value());
    EXPECT_EQ(valid->some.avg60_centipercent, 29U);
    EXPECT_FALSE(valid->full.has_value());
    ASSERT_FALSE(out_of_range.has_value());
    EXPECT_EQ(out_of_range.error(), CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
}

} // namespace
} // namespace memoptima::linux::detail

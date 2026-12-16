#include "strict_json_parser.hpp"

#include <gtest/gtest.h>

#include <string>

namespace memoptima::detail {
namespace {

TEST(StrictJsonParser, ParsesValidJson) {
    const auto parsed = parse_strict_json(R"({"containers":[{"id":"a"}]})");

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ((*parsed)["containers"][0]["id"], "a");
}

TEST(StrictJsonParser, RejectsTopLevelDuplicateKey) {
    const auto parsed = parse_strict_json(R"({"record_type":"sample","record_type":"sample"})");

    ASSERT_FALSE(parsed.has_value());
    const auto *duplicate = std::get_if<StrictJsonDuplicateKey>(&parsed.error());
    ASSERT_NE(duplicate, nullptr);
    EXPECT_EQ(duplicate->object_path, "$");
    EXPECT_EQ(duplicate->key, "record_type");
}

TEST(StrictJsonParser, RejectsNestedDuplicateKeyWithArrayPath) {
    const auto parsed = parse_strict_json(
        R"({"containers":[{"memory":{"current_bytes":"1","current_bytes":"2"}}]})");

    ASSERT_FALSE(parsed.has_value());
    const auto *duplicate = std::get_if<StrictJsonDuplicateKey>(&parsed.error());
    ASSERT_NE(duplicate, nullptr);
    EXPECT_EQ(duplicate->object_path, "$.containers[0].memory");
    EXPECT_EQ(duplicate->key, "current_bytes");
}

TEST(StrictJsonParser, DetectsDuplicatesAfterJsonEscapeDecoding) {
    const auto parsed = parse_strict_json(R"({"a":1,"\u0061":2})");

    ASSERT_FALSE(parsed.has_value());
    const auto *duplicate = std::get_if<StrictJsonDuplicateKey>(&parsed.error());
    ASSERT_NE(duplicate, nullptr);
    EXPECT_EQ(duplicate->key, "a");
}

TEST(StrictJsonParser, DoesNotTreatKeysInSeparateObjectsAsDuplicates) {
    const auto parsed = parse_strict_json(R"({"first":{"id":1},"second":{"id":2}})");

    EXPECT_TRUE(parsed.has_value());
}

TEST(StrictJsonParser, DoesNotTreatKeysAtDifferentDepthsAsDuplicates) {
    const auto parsed = parse_strict_json(R"({"id":1,"nested":{"id":2}})");

    EXPECT_TRUE(parsed.has_value());
}

TEST(StrictJsonParser, UsesUnambiguousPathsForNonIdentifierKeys) {
    const auto dotted = parse_strict_json(R"({"a.b":{"value":1,"value":2}})");
    const auto empty = parse_strict_json(R"({"":{"value":1,"value":2}})");

    ASSERT_FALSE(dotted.has_value());
    ASSERT_FALSE(empty.has_value());
    const auto *dotted_duplicate = std::get_if<StrictJsonDuplicateKey>(&dotted.error());
    const auto *empty_duplicate = std::get_if<StrictJsonDuplicateKey>(&empty.error());
    ASSERT_NE(dotted_duplicate, nullptr);
    ASSERT_NE(empty_duplicate, nullptr);
    EXPECT_EQ(dotted_duplicate->object_path, R"($["a.b"])");
    EXPECT_EQ(empty_duplicate->object_path, R"($[""])");
}

TEST(StrictJsonParser, GivesInvalidJsonPrecedenceOverDuplicateKey) {
    const auto parsed = parse_strict_json(R"({"a":1,"a":2)");

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonInvalidJson>(parsed.error()));
}

TEST(StrictJsonParser, AllowsExactlyMaximumNestingDepth) {
    const std::string input(kStrictJsonMaximumNestingDepth, '[');
    const std::string closing(kStrictJsonMaximumNestingDepth, ']');
    const auto parsed = parse_strict_json(input + "0" + closing);

    EXPECT_TRUE(parsed.has_value());
}

TEST(StrictJsonParser, RejectsNestingBeyondMaximumDepth) {
    const std::string input(kStrictJsonMaximumNestingDepth + 1U, '[');
    const std::string closing(kStrictJsonMaximumNestingDepth + 1U, ']');
    const auto parsed = parse_strict_json(input + "0" + closing);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonNestingTooDeep>(parsed.error()));
}

TEST(StrictJsonParser, IgnoresBracketsWithinStringsDuringNestingPrescan) {
    const auto parsed = parse_strict_json(R"({"text":"[ { ] } and \\\" still quoted"})");

    EXPECT_TRUE(parsed.has_value());
}

TEST(StrictJsonParser, GivesNestingLimitPrecedenceOverInvalidJson) {
    const std::string input(kStrictJsonMaximumNestingDepth + 1U, '[');
    const auto parsed = parse_strict_json(input);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonNestingTooDeep>(parsed.error()));
}

TEST(StrictJsonParser, RejectsValuesBeyondConfiguredNodeLimit) {
    StrictJsonResourceLimits limits;
    limits.maximum_nodes = 1U;
    const auto parsed = parse_strict_json("[0]", limits);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(parsed.error()));
}

TEST(StrictJsonParser, RejectsObjectMembersBeyondConfiguredLimit) {
    StrictJsonResourceLimits limits;
    limits.maximum_object_members = 1U;
    const auto parsed = parse_strict_json(R"({"first":0,"second":0})", limits);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(parsed.error()));
}

TEST(StrictJsonParser, RejectsDecodedStringsAndKeysBeyondConfiguredLimits) {
    StrictJsonResourceLimits string_limits;
    string_limits.maximum_decoded_string_bytes = 1U;
    StrictJsonResourceLimits key_limits;
    key_limits.maximum_key_bytes = 1U;

    const auto long_string = parse_strict_json(R"({"key":"ab"})", string_limits);
    const auto long_key = parse_strict_json(R"({"ab":0})", key_limits);

    ASSERT_FALSE(long_string.has_value());
    ASSERT_FALSE(long_key.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(long_string.error()));
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(long_key.error()));
}

TEST(StrictJsonParser, RejectsNamedArraysBeyondConfiguredLimit) {
    StrictJsonResourceLimits limits;
    limits.maximum_containers = 1U;
    const auto parsed = parse_strict_json(R"({"containers":[0,0]})", limits);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(parsed.error()));
}

TEST(StrictJsonParser, LimitsSchemaV2DiagnosticArraysIndependently) {
    StrictJsonResourceLimits limits;
    limits.maximum_not_exposed_metrics = 1U;
    limits.maximum_unavailable_sources = 1U;

    const auto metrics =
        parse_strict_json(R"({"not_exposed_metrics":["memory.current","memory.min"]})", limits);
    const auto sources = parse_strict_json(
        R"({"unavailable_sources":[{"source":"memory.current"},{"source":"memory.min"}]})", limits);

    ASSERT_FALSE(metrics.has_value());
    ASSERT_FALSE(sources.has_value());
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(metrics.error()));
    EXPECT_TRUE(std::holds_alternative<StrictJsonResourceLimitExceeded>(sources.error()));
}

TEST(StrictJsonParser, AppliesNoResourceLimitsByDefault) {
    const auto parsed = parse_strict_json(R"({"first":0,"second":0})");

    EXPECT_TRUE(parsed.has_value());
}

} // namespace
} // namespace memoptima::detail

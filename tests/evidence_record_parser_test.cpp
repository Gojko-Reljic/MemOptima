#include <memoptima/evidence_record_parser.hpp>
#include <memoptima/sampling/output_contract.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <ranges>
#include <string>

namespace memoptima {
namespace {

std::string sample_record(std::string discovery_warnings, std::string containers) {
    return R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":)" +
           std::move(discovery_warnings) + R"(,"containers":)" + std::move(containers) + "}";
}

std::string valid_container(std::string cgroup_path, std::string unavailable_metrics = "[]",
                            std::string findings = "[]", std::string unavailable_evidence = "[]") {
    return R"({"container_id":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","cgroup_path":")" +
           std::move(cgroup_path) +
           R"(","memory":{"current_bytes":"1","high_bytes":"max","max_bytes":"2","events":{"high":"0","max":"0","oom":"0","oom_kill":"0"},"stat":{"anonymous_bytes":"1","file_backed_bytes":"0"},"swap_current_bytes":"0","psi":{"some":null,"full":null},"unavailable_metrics":)" +
           std::move(unavailable_metrics) +
           R"(},"assessment":{"overall_risk":"low","coverage":"complete","findings":)" +
           std::move(findings) + R"(,"unavailable_evidence":)" + std::move(unavailable_evidence) +
           "}}";
}

std::string array_with_items(std::size_t count) {
    std::string array{"["};
    for (std::size_t index{}; index < count; ++index) {
        if (index != 0U)
            array += ',';
        array += '0';
    }
    array += ']';
    return array;
}

std::string object_with_members(std::size_t count) {
    std::string object{"{"};
    for (std::size_t index{}; index < count; ++index) {
        if (index != 0U)
            object += ',';
        object += R"("member)" + std::to_string(index) + R"(":0)";
    }
    object += '}';
    return object;
}

TEST(EvidenceRecordParser, ParsesSupportedRootRecords) {
    const auto parsed = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})",
        7);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->type, EvidenceRecordType::sample);
    EXPECT_FALSE(parsed->canonical_json.empty());
}

TEST(EvidenceRecordParser, ReportsPreciseRootValidationErrors) {
    const auto invalid_json = parse_evidence_record("{", 3);
    const auto unsupported_version =
        parse_evidence_record(R"({"record_type":"sample","schema_version":2})", 4);
    const auto unknown_type =
        parse_evidence_record(R"({"record_type":"other","schema_version":1})", 5);

    ASSERT_FALSE(invalid_json.has_value());
    ASSERT_FALSE(unsupported_version.has_value());
    ASSERT_FALSE(unknown_type.has_value());
    EXPECT_EQ(invalid_json.error().front().line_number, 3U);
    EXPECT_EQ(invalid_json.error().front().code, EvidenceValidationErrorCode::invalid_json);
    EXPECT_EQ(unsupported_version.error().front().json_path, "$.schema_version");
    EXPECT_EQ(unsupported_version.error().front().code,
              EvidenceValidationErrorCode::unsupported_schema_version);
    EXPECT_EQ(unknown_type.error().front().json_path, "$.record_type");
    EXPECT_EQ(unknown_type.error().front().code, EvidenceValidationErrorCode::invalid_record_type);
}

TEST(EvidenceRecordParser, RetainsAtMostTwentySchemaValidationDiagnostics) {
    const auto parsed = parse_evidence_record(sample_record("[]", "[{},{},{},{},{},{}]"), 8);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().size(), 20U);
}

TEST(EvidenceRecordParser, RejectsResourceLimitsBeforeSchemaValidation) {
    const auto too_many_containers = parse_evidence_record(
        sample_record("[]", array_with_items(sampling::kSamplingMaximumContainersPerSample + 1U)),
        1);
    const auto too_many_object_members = parse_evidence_record(
        object_with_members(sampling::kSamplingMaximumJsonObjectMembers + 1U), 2);
    const auto too_long_string = parse_evidence_record(
        R"({"text":")" + std::string(sampling::kSamplingMaximumDecodedJsonStringBytes + 1U, 'x') +
            R"("})",
        3);
    const auto too_long_key = parse_evidence_record(
        R"({")" + std::string(sampling::kSamplingMaximumDecodedJsonKeyBytes + 1U, 'x') + R"(":0})",
        4);

    const auto has_resource_error = [](const auto &result, std::string_view detail) {
        return !result.has_value() && result.error().size() == 1U &&
               result.error().front().code == EvidenceValidationErrorCode::invalid_value &&
               result.error().front().json_path == "$" && result.error().front().detail == detail;
    };
    EXPECT_TRUE(
        has_resource_error(too_many_containers, "A JSON array exceeds the configured item limit."));
    EXPECT_TRUE(has_resource_error(too_many_object_members,
                                   "A JSON object exceeds the configured member limit."));
    EXPECT_TRUE(
        has_resource_error(too_long_string, "A decoded JSON string exceeds the configured limit."));
    EXPECT_TRUE(has_resource_error(too_long_key,
                                   "A decoded JSON member key exceeds the configured limit."));
}

TEST(EvidenceRecordParser, AppliesTheGlobalMemberLimitBeforeVersionSpecificValidation) {
    const std::string valid_v1_record = sample_record("[]", "[]");
    const auto eleven_member_v1_record =
        parse_evidence_record(valid_v1_record.substr(0, valid_v1_record.size() - 1U) +
                                  R"(,"unexpected_one":0,"unexpected_two":0})",
                              1);
    const auto seventeen_member_record = parse_evidence_record(object_with_members(17U), 2);

    ASSERT_FALSE(eleven_member_v1_record.has_value());
    ASSERT_FALSE(seventeen_member_record.has_value());
    EXPECT_TRUE(std::ranges::any_of(eleven_member_v1_record.error(), [](const auto &error) {
        return error.code == EvidenceValidationErrorCode::unknown_field;
    }));
    EXPECT_TRUE(std::ranges::none_of(eleven_member_v1_record.error(), [](const auto &error) {
        return error.detail == "A JSON object exceeds the configured member limit.";
    }));
    ASSERT_EQ(seventeen_member_record.error().size(), 1U);
    EXPECT_EQ(seventeen_member_record.error().front().code,
              EvidenceValidationErrorCode::invalid_value);
    EXPECT_EQ(seventeen_member_record.error().front().detail,
              "A JSON object exceeds the configured member limit.");
}

TEST(EvidenceRecordParser, RejectsDuplicateKeysWithPrecisePaths) {
    const auto top_level =
        parse_evidence_record(R"({"record_type":"sample","record_type":"sample"})", 1);
    const auto nested = parse_evidence_record(
        R"({"containers":[{}, {"memory":{"current_bytes":"1","current_bytes":"2"}}]})", 2);
    const auto escaped = parse_evidence_record(R"({"a":1,"\u0061":2})", 3);

    ASSERT_FALSE(top_level.has_value());
    ASSERT_FALSE(nested.has_value());
    ASSERT_FALSE(escaped.has_value());
    EXPECT_EQ(top_level.error().front().code, EvidenceValidationErrorCode::duplicate_key);
    EXPECT_EQ(top_level.error().front().json_path, "$.record_type");
    EXPECT_EQ(nested.error().front().code, EvidenceValidationErrorCode::duplicate_key);
    EXPECT_EQ(nested.error().front().json_path, "$.containers[1].memory.current_bytes");
    EXPECT_EQ(escaped.error().front().code, EvidenceValidationErrorCode::duplicate_key);
    EXPECT_EQ(escaped.error().front().json_path, "$.a");
}

TEST(EvidenceRecordParser, DoesNotTreatKeysInSeparateContainersAsDuplicates) {
    const auto parsed = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"containers":[{"unknown":1},{"unknown":2}]})",
        1);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_TRUE(std::ranges::none_of(parsed.error(), [](const auto &error) {
        return error.code == EvidenceValidationErrorCode::duplicate_key;
    }));
}

TEST(EvidenceRecordParser, EnforcesTheStrictJsonNestingLimit) {
    const std::string nested_65(65U, '[');
    const std::string closing_65(65U, ']');
    const std::string nested_64(64U, '[');
    const std::string closing_64(64U, ']');
    const auto too_deep = parse_evidence_record(nested_65 + "0" + closing_65, 1);
    const auto within_limit = parse_evidence_record(nested_64 + "0" + closing_64, 2);

    ASSERT_FALSE(too_deep.has_value());
    ASSERT_FALSE(within_limit.has_value());
    EXPECT_EQ(too_deep.error().front().code, EvidenceValidationErrorCode::nesting_too_deep);
    EXPECT_EQ(too_deep.error().front().json_path, "$");
    EXPECT_EQ(within_limit.error().front().code, EvidenceValidationErrorCode::root_not_object);
}

TEST(EvidenceRecordParser, AcceptsCarriageReturnAsJsonWhitespace) {
    const auto parsed =
        parse_evidence_record("{\"record_type\":\"other\",\"schema_version\":1}\r", 1);

    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().front().code, EvidenceValidationErrorCode::invalid_record_type);
}

TEST(EvidenceRecordParser, UsesUnambiguousPathsForUnknownMemberNames) {
    const auto parsed =
        parse_evidence_record(R"({"record_type":"sample","schema_version":1,"a.b":true})", 1);

    ASSERT_FALSE(parsed.has_value());
    const auto unknown = std::ranges::find_if(parsed.error(), [](const auto &error) {
        return error.code == EvidenceValidationErrorCode::unknown_field;
    });
    ASSERT_NE(unknown, parsed.error().end());
    EXPECT_EQ(unknown->json_path, R"($["a.b"])");
}

TEST(EvidenceRecordParser, ValidatesClosedSessionStartAndSessionEndRecords) {
    const auto start = parse_evidence_record(
        R"({"record_type":"session_start","schema_version":1,"application_version":"0.4.0","started_at_utc":"2026-11-13T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})",
        1);
    const auto end = parse_evidence_record(
        R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":1,"ended_at_utc":"2026-11-13T12:00:00.100Z","failure":null})",
        2);

    EXPECT_TRUE(start.has_value());
    EXPECT_TRUE(end.has_value());
}

TEST(EvidenceRecordParser, RejectsInvalidStartAndEndContracts) {
    const auto unknown = parse_evidence_record(
        R"({"record_type":"session_start","schema_version":1,"extra":true})", 9);
    const auto bad_permissions = parse_evidence_record(
        R"({"record_type":"session_start","schema_version":1,"application_version":"0.4.0","started_at_utc":"x","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"1","output_permissions_octal":"0644","flush_after_each_record":true,"host_identifiers_included":false})",
        10);
    const auto contradictory_end = parse_evidence_record(
        R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":0,"ended_at_utc":"x","failure":{"code":"output_write_failed"}})",
        11);

    ASSERT_FALSE(unknown.has_value());
    ASSERT_FALSE(bad_permissions.has_value());
    ASSERT_FALSE(contradictory_end.has_value());
    EXPECT_EQ(unknown.error().front().code, EvidenceValidationErrorCode::missing_required_field);
    EXPECT_EQ(bad_permissions.error().back().json_path, "$.output_permissions_octal");
    EXPECT_EQ(contradictory_end.error().back().json_path, "$.failure");
}

TEST(EvidenceRecordParser, RejectsInvalidTimestampsOverflowAndFailureObjects) {
    const auto invalid_start = parse_evidence_record(
        R"({"record_type":"session_start","schema_version":1,"application_version":"0.5.0","started_at_utc":"2026-11-13","requested_sample_count":1,"requested_interval_ms":"18446744073709551616","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})",
        16);
    const auto invalid_end = parse_evidence_record(
        R"({"record_type":"session_end","schema_version":1,"outcome":"failed","completed_sample_count":0,"ended_at_utc":"2026-11-13T12:00:00.000Z","failure":{"code":"unknown","detail":1,"extra":true}})",
        17);
    const auto overflowing_terminal_count = parse_evidence_record(
        R"({"record_type":"session_end","schema_version":1,"outcome":"completed","completed_sample_count":4294967296,"ended_at_utc":"2026-11-13T12:00:00.000Z","failure":null})",
        18);

    ASSERT_FALSE(invalid_start.has_value());
    ASSERT_FALSE(invalid_end.has_value());
    ASSERT_FALSE(overflowing_terminal_count.has_value());
    EXPECT_TRUE(
        std::ranges::any_of(invalid_start.error(), [](const EvidenceValidationError &error) {
            return error.json_path == "$.started_at_utc";
        }));
    EXPECT_TRUE(
        std::ranges::any_of(invalid_start.error(), [](const EvidenceValidationError &error) {
            return error.json_path == "$.requested_interval_ms";
        }));
    EXPECT_TRUE(std::ranges::any_of(invalid_end.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.failure.extra";
    }));
    EXPECT_TRUE(std::ranges::any_of(invalid_end.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.failure.code";
    }));
    EXPECT_EQ(overflowing_terminal_count.error().front().json_path, "$.completed_sample_count");
    EXPECT_EQ(overflowing_terminal_count.error().front().code,
              EvidenceValidationErrorCode::invalid_value);

    const auto invalid_calendar = parse_evidence_record(
        R"({"record_type":"session_start","schema_version":1,"application_version":"0.5.0","started_at_utc":"2026-02-30T12:00:00.000Z","requested_sample_count":1,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})",
        19);
    ASSERT_FALSE(invalid_calendar.has_value());
    EXPECT_EQ(invalid_calendar.error().front().json_path, "$.started_at_utc");
}

TEST(EvidenceRecordParser, EnforcesTrustBoundaryScalarConstraints) {
    const auto invalid_application_version = parse_evidence_record(
        R"({"record_type":"session_start","schema_version":1,"application_version":"0.9.0\u001b","started_at_utc":"2026-11-13T12:00:00.000Z","requested_sample_count":4294967296,"requested_interval_ms":"100","output_max_bytes":"536870912","output_permissions_octal":"0600","flush_after_each_record":true,"host_identifiers_included":false})",
        19);
    const auto invalid_sample_sequence = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":4294967296,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})",
        20);
    const auto invalid_container_id = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"gggggggggggggggggggggggggggggggggggggggggggggggggggggggggggggggg","cgroup_path":"/docker/example","memory":{},"assessment":{}}]})",
        21);

    ASSERT_FALSE(invalid_application_version.has_value());
    ASSERT_FALSE(invalid_sample_sequence.has_value());
    ASSERT_FALSE(invalid_container_id.has_value());
    EXPECT_TRUE(std::ranges::any_of(invalid_application_version.error(),
                                    [](const EvidenceValidationError &error) {
                                        return error.json_path == "$.application_version";
                                    }));
    EXPECT_TRUE(std::ranges::any_of(invalid_application_version.error(),
                                    [](const EvidenceValidationError &error) {
                                        return error.json_path == "$.requested_sample_count";
                                    }));
    EXPECT_EQ(invalid_sample_sequence.error().front().json_path, "$.sample_sequence");
    EXPECT_TRUE(
        std::ranges::any_of(invalid_container_id.error(), [](const EvidenceValidationError &error) {
            return error.json_path == "$.containers[0].container_id";
        }));
}

TEST(EvidenceRecordParser, BoundsUntrustedFreeTextAtFourKiB) {
    const std::string at_limit(4096U, 'x');
    const std::string over_limit(4097U, 'x');

    const auto valid_container_path =
        parse_evidence_record(sample_record("[]", "[" + valid_container(at_limit) + "]"), 1);
    const auto invalid_container_path =
        parse_evidence_record(sample_record("[]", "[" + valid_container(over_limit) + "]"), 2);
    const auto valid_warning_path = parse_evidence_record(
        sample_record(
            R"([{"code":"warning","cgroup_path":")" + at_limit + R"(","detail":"detail"}])", "[]"),
        3);
    const auto invalid_warning_path =
        parse_evidence_record(sample_record(R"([{"code":"warning","cgroup_path":")" + over_limit +
                                                R"(","detail":"detail"}])",
                                            "[]"),
                              4);
    const auto invalid_warning_detail = parse_evidence_record(
        sample_record(R"([{"code":"warning","cgroup_path":"/docker/example","detail":")" +
                          over_limit + R"("}])",
                      "[]"),
        5);
    const auto invalid_diagnostic = parse_evidence_record(
        sample_record("[]", "[" +
                                valid_container("/docker/example",
                                                R"([{"code":"read_failed","source":")" +
                                                    over_limit + R"(","detail":"detail"}])") +
                                "]"),
        6);
    const auto invalid_recommendation = parse_evidence_record(
        sample_record(
            "[]", "[" +
                      valid_container(
                          "/docker/example", "[]",
                          R"([{"code":"finding","risk":"low","evidence":[],"recommendation":")" +
                              over_limit + R"("}])") +
                      "]"),
        7);
    const auto invalid_failure = parse_evidence_record(
        R"({"record_type":"session_end","schema_version":1,"outcome":"failed","completed_sample_count":0,"ended_at_utc":"2026-11-13T12:00:00.000Z","failure":{"code":"output_write_failed","detail":")" +
            over_limit + R"("}})",
        8);

    EXPECT_TRUE(valid_container_path.has_value());
    EXPECT_TRUE(valid_warning_path.has_value());
    const auto has_resource_error = [](const auto &result) {
        return !result.has_value() && result.error().size() == 1U &&
               result.error().front().code == EvidenceValidationErrorCode::invalid_value &&
               result.error().front().json_path == "$";
    };
    EXPECT_TRUE(has_resource_error(invalid_container_path));
    EXPECT_TRUE(has_resource_error(invalid_warning_path));
    EXPECT_TRUE(has_resource_error(invalid_warning_detail));
    EXPECT_TRUE(has_resource_error(invalid_diagnostic));
    EXPECT_TRUE(has_resource_error(invalid_recommendation));
    EXPECT_TRUE(has_resource_error(invalid_failure));
}

TEST(EvidenceRecordParser, BoundsSchemaV1DiagnosticAndFindingCodesAtFourKiB) {
    const std::string at_limit(4096U, 'x');
    const std::string over_limit(4097U, 'x');
    const auto warning = [](const std::string &code) {
        return R"([{"code":")" + code + R"(","cgroup_path":"/docker/example","detail":"detail"}])";
    };
    const auto diagnostic = [](const std::string &code) {
        return R"([{"code":")" + code + R"(","source":"source","detail":"detail"}])";
    };
    const auto finding = [](const std::string &code) {
        return R"([{"code":")" + code + R"(","risk":"low","evidence":[],"recommendation":"act"}])";
    };
    const auto finding_evidence = [](const std::string &code) {
        return R"([{"code":"finding","risk":"low","evidence":[{"code":")" + code +
               R"(","value":"1"}],"recommendation":"act"}])";
    };

    const auto valid_warning = parse_evidence_record(sample_record(warning(at_limit), "[]"), 1);
    const auto invalid_warning = parse_evidence_record(sample_record(warning(over_limit), "[]"), 2);
    const auto valid_metric = parse_evidence_record(
        sample_record("[]", "[" + valid_container("/docker/example", diagnostic(at_limit)) + "]"),
        3);
    const auto invalid_metric = parse_evidence_record(
        sample_record("[]", "[" + valid_container("/docker/example", diagnostic(over_limit)) + "]"),
        4);
    const auto valid_unavailable_evidence = parse_evidence_record(
        sample_record(
            "[]", "[" + valid_container("/docker/example", "[]", "[]", diagnostic(at_limit)) + "]"),
        5);
    const auto invalid_unavailable_evidence = parse_evidence_record(
        sample_record("[]",
                      "[" + valid_container("/docker/example", "[]", "[]", diagnostic(over_limit)) +
                          "]"),
        6);
    const auto valid_finding = parse_evidence_record(
        sample_record("[]",
                      "[" + valid_container("/docker/example", "[]", finding(at_limit)) + "]"),
        7);
    const auto invalid_finding = parse_evidence_record(
        sample_record("[]",
                      "[" + valid_container("/docker/example", "[]", finding(over_limit)) + "]"),
        8);
    const auto valid_finding_evidence = parse_evidence_record(
        sample_record(
            "[]", "[" + valid_container("/docker/example", "[]", finding_evidence(at_limit)) + "]"),
        9);
    const auto invalid_finding_evidence = parse_evidence_record(
        sample_record("[]",
                      "[" + valid_container("/docker/example", "[]", finding_evidence(over_limit)) +
                          "]"),
        10);

    EXPECT_TRUE(valid_warning.has_value());
    EXPECT_TRUE(valid_metric.has_value());
    EXPECT_TRUE(valid_unavailable_evidence.has_value());
    EXPECT_TRUE(valid_finding.has_value());
    EXPECT_TRUE(valid_finding_evidence.has_value());
    const auto has_resource_error = [](const auto &result) {
        return !result.has_value() && result.error().size() == 1U &&
               result.error().front().code == EvidenceValidationErrorCode::invalid_value &&
               result.error().front().json_path == "$";
    };
    EXPECT_TRUE(has_resource_error(invalid_warning));
    EXPECT_TRUE(has_resource_error(invalid_metric));
    EXPECT_TRUE(has_resource_error(invalid_unavailable_evidence));
    EXPECT_TRUE(has_resource_error(invalid_finding));
    EXPECT_TRUE(has_resource_error(invalid_finding_evidence));
}

TEST(EvidenceRecordParser, RejectsMalformedWarningsAndFindingEvidence) {
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[{"code":"warning","cgroup_path":"/x","detail":1,"extra":true}],"containers":[{"container_id":"a","cgroup_path":"/cgroup/a","memory":{},"assessment":{"overall_risk":"low","coverage":"complete","findings":[{"code":"finding","risk":"high","evidence":[{"code":"metric","value":"18446744073709551616","extra":true}],"recommendation":"act"}],"unavailable_evidence":[]}}]})",
        18);

    ASSERT_FALSE(invalid.has_value());
    EXPECT_TRUE(std::ranges::any_of(invalid.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.discovery_warnings[0].detail";
    }));
    EXPECT_TRUE(std::ranges::any_of(invalid.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.containers[0].assessment.findings[0].evidence[0].extra";
    }));
}

TEST(EvidenceRecordParser, RejectsWrongNestedCollectionTypes) {
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"a","cgroup_path":"/cgroup/a","memory":{"unavailable_metrics":{}},"assessment":{"overall_risk":"low","coverage":"complete","findings":{},"unavailable_evidence":[]}}]})",
        19);

    ASSERT_FALSE(invalid.has_value());
    EXPECT_TRUE(std::ranges::any_of(invalid.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.containers[0].memory.unavailable_metrics";
    }));
    EXPECT_TRUE(std::ranges::any_of(invalid.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.containers[0].assessment.findings";
    }));
}

TEST(EvidenceRecordParser, ValidatesTheSampleRecordEnvelope) {
    const auto sample = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[]})",
        4);
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":0,"planned_offset_ms":"00","captured_at_utc":1,"schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":{},"containers":[]})",
        5);

    EXPECT_TRUE(sample.has_value());
    ASSERT_FALSE(invalid.has_value());
    EXPECT_GE(invalid.error().size(), 3U);
}

TEST(EvidenceRecordParser, RejectsInvalidContainerAssessmentBeforeAggregation) {
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"a","cgroup_path":"/cgroup/a","memory":{},"assessment":{"overall_risk":"unknown","coverage":"complete","findings":[],"unavailable_evidence":[],"extra":true}}]})",
        12);

    ASSERT_FALSE(invalid.has_value());
    ASSERT_GE(invalid.error().size(), 2U);
    EXPECT_EQ(invalid.error().back().json_path, "$.containers[0].assessment.overall_risk");
}

TEST(EvidenceRecordParser, RejectsInvalidRawMemoryMetricTypes) {
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"a","cgroup_path":"/cgroup/a","memory":{"current_bytes":"1","high_bytes":"max","max_bytes":"2","events":{"high":"0","max":"0","oom":"0","oom_kill":1},"stat":{"anonymous_bytes":"1","file_backed_bytes":"1"},"swap_current_bytes":"0","psi":{},"unavailable_metrics":[]},"assessment":{"overall_risk":"low","coverage":"complete","findings":[],"unavailable_evidence":[]}}]})",
        13);

    ASSERT_FALSE(invalid.has_value());
    EXPECT_TRUE(std::ranges::any_of(invalid.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.containers[0].memory.events.oom_kill";
    }));
}

TEST(EvidenceRecordParser, RejectsPsiAveragesOutsideTheSupportedRange) {
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"a","cgroup_path":"/cgroup/a","memory":{"current_bytes":"1","high_bytes":"max","max_bytes":"2","events":{"high":"0","max":"0","oom":"0","oom_kill":"0"},"stat":{"anonymous_bytes":"1","file_backed_bytes":"1"},"swap_current_bytes":"0","psi":{"some":{"average_10_seconds":101.0,"average_60_seconds":0.0,"average_300_seconds":0.0,"total_microseconds":"0"},"full":null},"unavailable_metrics":[]},"assessment":{"overall_risk":"low","coverage":"complete","findings":[],"unavailable_evidence":[]}}]})",
        14);

    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().back().json_path,
              "$.containers[0].memory.psi.some.average_10_seconds");
}

TEST(EvidenceRecordParser, RejectsMalformedUnavailableMetricDiagnostics) {
    const auto invalid = parse_evidence_record(
        R"({"record_type":"sample","schema_version":1,"sample_sequence":1,"planned_offset_ms":"0","captured_at_utc":"2026-11-13T12:00:00.000Z","schedule_delay_ms":"0","skipped_container_count":"0","discovery_warnings":[],"containers":[{"container_id":"a","cgroup_path":"/cgroup/a","memory":{"current_bytes":null,"high_bytes":"max","max_bytes":"2","events":{"high":"0","max":"0","oom":"0","oom_kill":"0"},"stat":{"anonymous_bytes":"1","file_backed_bytes":"1"},"swap_current_bytes":"0","psi":{"some":null,"full":null},"unavailable_metrics":[{"code":"file_read_failed","source":"memory.current","detail":1}]},"assessment":{"overall_risk":"low","coverage":"partial","findings":[],"unavailable_evidence":[]}}]})",
        15);

    ASSERT_FALSE(invalid.has_value());
    EXPECT_TRUE(std::ranges::any_of(invalid.error(), [](const EvidenceValidationError &error) {
        return error.json_path == "$.containers[0].memory.unavailable_metrics[0].detail";
    }));
}

} // namespace
} // namespace memoptima

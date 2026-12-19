#include "evidence_record_invariants.hpp"

#include <memoptima/evidence_record_parser.hpp>

#include "evidence_record_parser_internal.hpp"

#include <string_view>

namespace memoptima::test {
namespace {
[[noreturn]] void fail() { __builtin_trap(); }
} // namespace

void verify_evidence_record_invariants(const std::uint8_t *const data, const std::size_t size) {
    const char *const bytes = size == 0U ? "" : reinterpret_cast<const char *>(data);
    const std::string_view line{bytes, size};
    const auto parsed = parse_evidence_record(line, 17U);
    const auto accepted = detail::parse_validated_evidence_record(line, 17U, true);
    if (!accepted.has_value()) {
        if (parsed.has_value() || accepted.error().empty() || accepted.error().size() > 20U)
            fail();
        for (const auto &error : accepted.error())
            if (error.line_number != 17U || error.detail.empty())
                fail();
    } else {
        const auto &record = accepted->value;
        const bool v2 = record.at("schema_version") == 2;
        if (v2 == parsed.has_value())
            fail();
        const auto count = v2 && accepted->type == EvidenceRecordType::sample
                               ? record.at("containers").size()
                               : 0U;
        if (accepted->memory.size() != count)
            fail();
        const auto canonical = record.dump();
        const auto replay = detail::parse_validated_evidence_record(canonical, 18U, true);
        if (!replay.has_value() || replay->type != accepted->type ||
            replay->value.dump() != canonical || replay->memory.size() != count)
            fail();
        if (parsed.has_value() &&
            (parsed->type != accepted->type || parsed->canonical_json != canonical))
            fail();
    }
    if (!parsed.has_value()) {
        if (parsed.error().empty() || parsed.error().size() > 20U)
            fail();
        for (const auto &error : parsed.error())
            if (error.line_number != 17U || error.detail.empty())
                fail();
        return;
    }
    if (parsed->canonical_json.empty())
        fail();
    const auto round_trip = parse_evidence_record(parsed->canonical_json, 18U);
    if (!round_trip.has_value() || round_trip->type != parsed->type ||
        round_trip->canonical_json != parsed->canonical_json)
        fail();
}
} // namespace memoptima::test

#include "typed_evidence_artifact_reader.hpp"

#include "utc_timestamp_parser.hpp"

#include <nlohmann/json.hpp>

#include <charconv>
#include <string>
#include <string_view>
#include <utility>

namespace memoptima::detail {
namespace {

using Json = nlohmann::ordered_json;

[[nodiscard]] std::unexpected<EvidenceArtifactTraversalError> typed_error(std::uint64_t line_number,
                                                                          std::string detail) {
    return std::unexpected(EvidenceArtifactTraversalError{
        .detail = "Line " + std::to_string(line_number) + ": " + std::move(detail),
    });
}

[[nodiscard]] std::expected<std::uint64_t, EvidenceArtifactTraversalError>
parse_decimal(const Json &value, std::uint64_t line_number, std::string_view field_name) {
    const std::string text = value.get<std::string>();
    std::uint64_t parsed{};
    const auto [position, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (error != std::errc{} || position != text.data() + text.size()) {
        return typed_error(line_number, std::string{field_name} + " cannot be converted safely.");
    }
    return parsed;
}

[[nodiscard]] std::expected<std::chrono::sys_time<std::chrono::milliseconds>,
                            EvidenceArtifactTraversalError>
parse_timestamp(const Json &value, std::uint64_t line_number, std::string_view field_name) {
    const auto parsed = parse_canonical_utc_timestamp(value.get<std::string>());
    if (!parsed.has_value()) {
        return typed_error(line_number,
                           std::string{field_name} + " is invalid: " + parsed.error().detail);
    }
    return *parsed;
}

[[nodiscard]] std::expected<TypedEvidenceMemoryLimit, EvidenceArtifactTraversalError>
parse_memory_limit(const Json &value, std::uint64_t line_number, std::string_view field_name) {
    if (value.is_null()) {
        return TypedEvidenceMemoryLimit{.kind = TypedEvidenceMemoryLimitKind::unavailable};
    }
    if (value == "max") {
        return TypedEvidenceMemoryLimit{.kind = TypedEvidenceMemoryLimitKind::unlimited};
    }
    const auto bytes = parse_decimal(value, line_number, field_name);
    if (!bytes.has_value()) {
        return std::unexpected(bytes.error());
    }
    return TypedEvidenceMemoryLimit{.kind = TypedEvidenceMemoryLimitKind::finite, .bytes = *bytes};
}

[[nodiscard]] std::expected<std::optional<std::uint64_t>, EvidenceArtifactTraversalError>
parse_optional_decimal(const Json &value, std::uint64_t line_number, std::string_view field_name) {
    if (value.is_null()) {
        return std::optional<std::uint64_t>{};
    }
    const auto parsed = parse_decimal(value, line_number, field_name);
    if (!parsed.has_value()) {
        return std::unexpected(parsed.error());
    }
    return std::optional<std::uint64_t>{*parsed};
}

[[nodiscard]] std::expected<TypedEvidenceContainerObservation, EvidenceArtifactTraversalError>
parse_container(const Json &value, std::uint64_t line_number) {
    const auto container_id = DockerContainerId::parse(value.at("container_id").get<std::string>());
    if (!container_id.has_value()) {
        return typed_error(line_number, "container_id is invalid: " + container_id.error().detail);
    }

    const auto &memory = value.at("memory");
    const auto current_memory =
        parse_optional_decimal(memory.at("current_bytes"), line_number, "memory.current_bytes");
    const auto high_memory =
        parse_memory_limit(memory.at("high_bytes"), line_number, "memory.high_bytes");
    const auto maximum_memory =
        parse_memory_limit(memory.at("max_bytes"), line_number, "memory.max_bytes");
    const auto high_events =
        parse_optional_decimal(memory.at("events").at("high"), line_number, "memory.events.high");
    const auto max_events =
        parse_optional_decimal(memory.at("events").at("max"), line_number, "memory.events.max");
    const auto oom_events =
        parse_optional_decimal(memory.at("events").at("oom"), line_number, "memory.events.oom");
    const auto oom_kills = parse_optional_decimal(memory.at("events").at("oom_kill"), line_number,
                                                  "memory.events.oom_kill");
    if (!current_memory.has_value() || !high_memory.has_value() || !maximum_memory.has_value() ||
        !high_events.has_value() || !max_events.has_value() || !oom_events.has_value() ||
        !oom_kills.has_value()) {
        if (!current_memory.has_value())
            return std::unexpected(current_memory.error());
        if (!high_memory.has_value())
            return std::unexpected(high_memory.error());
        if (!maximum_memory.has_value())
            return std::unexpected(maximum_memory.error());
        if (!high_events.has_value())
            return std::unexpected(high_events.error());
        if (!max_events.has_value())
            return std::unexpected(max_events.error());
        if (!oom_events.has_value())
            return std::unexpected(oom_events.error());
        return std::unexpected(oom_kills.error());
    }
    return TypedEvidenceContainerObservation{
        .container_id = *container_id,
        .cgroup_path = value.at("cgroup_path").get<std::string>(),
        .current_memory_bytes = *current_memory,
        .high_memory = *high_memory,
        .maximum_memory = *maximum_memory,
        .high_events = *high_events,
        .max_events = *max_events,
        .oom_events = *oom_events,
        .oom_kills = *oom_kills,
    };
}

[[nodiscard]] std::expected<sampling::SamplingSessionOutcome, EvidenceArtifactTraversalError>
parse_outcome(const Json &value, std::uint64_t line_number) {
    const std::string outcome = value.get<std::string>();
    if (outcome == "completed") {
        return sampling::SamplingSessionOutcome::completed;
    }
    if (outcome == "interrupted") {
        return sampling::SamplingSessionOutcome::interrupted;
    }
    if (outcome == "failed") {
        return sampling::SamplingSessionOutcome::failed;
    }
    return typed_error(line_number, "session outcome is invalid.");
}

class TypedRecordAdapter final : public EvidenceArtifactRecordSink {
  public:
    explicit TypedRecordAdapter(TypedEvidenceArtifactSink &sink) : sink_{sink} {}
    bool accepts_schema_v2() const noexcept override { return sink_.accepts_schema_v2(); }

    std::expected<void, EvidenceArtifactTraversalError>
    consume(const EvidenceArtifactRecord &record) override {
        // The traversal layer has already validated this DOM, so this adapter can project only
        // the trend fields without parsing or duplicating the full schema validator.
        const Json &value = record.value;
        if (record.type == EvidenceRecordType::session_start) {
            const auto started_at =
                parse_timestamp(value.at("started_at_utc"), record.line_number, "started_at_utc");
            const auto interval = parse_decimal(value.at("requested_interval_ms"),
                                                record.line_number, "requested_interval_ms");
            if (!started_at.has_value()) {
                return std::unexpected(started_at.error());
            }
            if (!interval.has_value()) {
                return std::unexpected(interval.error());
            }
            return sink_.consume(TypedEvidenceSessionStart{
                .line_number = record.line_number,
                .started_at = *started_at,
                .application_version = value.at("application_version").get<std::string>(),
                .requested_sample_count = value.at("requested_sample_count").get<std::uint32_t>(),
                .requested_interval_ms = *interval,
                .schema_version = value.at("schema_version").get<std::uint32_t>(),
            });
        }
        if (record.type == EvidenceRecordType::sample) {
            const auto captured_at =
                parse_timestamp(value.at("captured_at_utc"), record.line_number, "captured_at_utc");
            if (!captured_at.has_value()) {
                return std::unexpected(captured_at.error());
            }
            const auto count = [&](std::string_view key) {
                return parse_decimal(value.at(key), record.line_number, key).value();
            };
            TypedEvidenceSample sample{.line_number = record.line_number,
                                       .sequence = value.at("sample_sequence").get<std::uint32_t>(),
                                       .captured_at = *captured_at,
                                       .skipped_container_count = 0,
                                       .discovery_warning_count = static_cast<std::uint32_t>(
                                           value.at("discovery_warnings").size()),
                                       .containers = {}};
            if (value.at("schema_version") == 2) {
                sample.invalid_container_id_entry_count = count("invalid_container_id_entry_count");
                sample.container_limit_omitted_entry_count =
                    count("container_limit_omitted_entry_count");
                // The closed validator has checked the sum for overflow.
                sample.skipped_container_count = *sample.invalid_container_id_entry_count +
                                                 *sample.container_limit_omitted_entry_count;
            } else
                sample.skipped_container_count = count("skipped_container_count");
            for (const auto &container : value.at("containers")) {
                const auto observation = parse_container(container, record.line_number);
                if (!observation.has_value()) {
                    return std::unexpected(observation.error());
                }
                sample.containers.push_back(*observation);
                if (!record.memory.empty())
                    sample.containers.back().schema_v2_memory =
                        &record.memory[sample.containers.size() - 1];
            }
            return sink_.consume(sample);
        }

        const auto ended_at =
            parse_timestamp(value.at("ended_at_utc"), record.line_number, "ended_at_utc");
        const auto outcome = parse_outcome(value.at("outcome"), record.line_number);
        if (!ended_at.has_value()) {
            return std::unexpected(ended_at.error());
        }
        if (!outcome.has_value()) {
            return std::unexpected(outcome.error());
        }
        return sink_.consume(TypedEvidenceSessionEnd{
            .line_number = record.line_number,
            .outcome = *outcome,
            .ended_at = *ended_at,
        });
    }

  private:
    TypedEvidenceArtifactSink &sink_;
};

} // namespace

std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse_typed_evidence_artifact(const std::filesystem::path &path,
                                 TypedEvidenceArtifactSink &sink) {
    TypedRecordAdapter adapter{sink};
    return traverse_evidence_artifact(path, adapter);
}

std::expected<EvidenceArtifactTraversalResult, EvidenceArtifactTraversalError>
traverse_typed_evidence_artifact_beneath(const std::filesystem::path &root,
                                         const std::filesystem::path &relative_path,
                                         TypedEvidenceArtifactSink &sink) {
    TypedRecordAdapter adapter{sink};
    return traverse_evidence_artifact_beneath(root, relative_path, adapter);
}

} // namespace memoptima::detail

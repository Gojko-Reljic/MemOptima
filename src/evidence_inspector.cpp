#include <memoptima/evidence_inspector.hpp>

#include "evidence_artifact_reader.hpp"

#include <nlohmann/json.hpp>

#include <charconv>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace memoptima {
namespace {

using Json = nlohmann::ordered_json;

int risk_rank(const std::string &risk) {
    if (risk == "critical") {
        return 3;
    }
    if (risk == "high") {
        return 2;
    }
    if (risk == "moderate") {
        return 1;
    }
    return 0;
}

struct PreviousObservation {
    std::uint32_t sample_sequence;
    std::string captured_at_utc;
    std::optional<std::uint64_t> high_events;
    std::optional<std::uint64_t> max_events;
    std::optional<std::uint64_t> oom_events;
    std::optional<std::uint64_t> oom_kills;
};

struct Aggregate {
    std::uint32_t samples_seen{};
    std::string first_seen_at_utc;
    std::string last_seen_at_utc;
    std::uint32_t unavailable_samples{};
    EvidenceInspectionEventCounterSummary oom_kills;
    EvidenceInspectionEventCounterSummary oom_events;
    EvidenceInspectionEventCounterSummary max_events;
    EvidenceInspectionEventCounterSummary high_events;
    std::uint32_t complete_event_interval_count{};
    std::uint32_t reset_observation_count{};
    std::string highest_risk{"low"};
    std::uint32_t partial_coverage_samples{};
    std::string last_risk;
    std::string last_coverage;
    std::optional<PreviousObservation> previous;
};

bool parse_decimal(std::string_view text, std::uint64_t &value) {
    const auto [position, conversion_error] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    return conversion_error == std::errc{} && position == text.data() + text.size();
}

std::string normalize_container_id(std::string value) {
    for (char &character : value)
        if (character >= 'A' && character <= 'F')
            character = static_cast<char>(character - 'A' + 'a');
    return value;
}

class InspectionSink final : public detail::EvidenceArtifactRecordSink {
  private:
    using ContainerIdentity = std::pair<std::string, std::string>;
    static constexpr std::size_t kMaximumIdentities = 4096;

  public:
    explicit InspectionSink(const std::filesystem::path &artifact_path)
        : summary_{.artifact_path = artifact_path,
                   .schema_version = 1,
                   .application_version = {},
                   .requested_sample_count = 0,
                   .requested_interval_ms = {},
                   .completed_sample_count = 0,
                   .first_capture_at_utc = {},
                   .last_capture_at_utc = {},
                   .discovery_warning_count = 0,
                   .skipped_container_count = 0,
                   .incomplete = false,
                   .terminal_outcome = {},
                   .containers = {}} {}

    std::expected<void, detail::EvidenceArtifactTraversalError>
    consume(const detail::EvidenceArtifactRecord &record) override {
        const Json value = Json::parse(record.canonical_json);
        if (record.type == EvidenceRecordType::session_start) {
            summary_.application_version = value.at("application_version").get<std::string>();
            summary_.requested_sample_count =
                value.at("requested_sample_count").get<std::uint32_t>();
            summary_.requested_interval_ms = value.at("requested_interval_ms").get<std::string>();
            return {};
        }
        if (record.type == EvidenceRecordType::session_end) {
            summary_.terminal_outcome = value.at("outcome").get<std::string>();
            return {};
        }

        ++summary_.completed_sample_count;
        const auto captured_at = value.at("captured_at_utc").get<std::string>();
        if (summary_.first_capture_at_utc.empty()) {
            summary_.first_capture_at_utc = captured_at;
        }
        summary_.last_capture_at_utc = captured_at;
        summary_.discovery_warning_count += value.at("discovery_warnings").size();

        std::uint64_t skipped{};
        if (!parse_decimal(value.at("skipped_container_count").get<std::string>(), skipped) ||
            skipped >
                std::numeric_limits<std::uint64_t>::max() - summary_.skipped_container_count) {
            return failure(record.line_number,
                           "skipped container count cannot be aggregated safely.");
        }
        summary_.skipped_container_count += skipped;

        const auto sample_sequence = value.at("sample_sequence").get<std::uint32_t>();
        std::set<ContainerIdentity> sample_identities;
        for (const auto &container : value.at("containers")) {
            const ContainerIdentity identity{
                normalize_container_id(container.at("container_id").get<std::string>()),
                container.at("cgroup_path").get<std::string>()};
            if (!sample_identities.insert(identity).second) {
                return failure(record.line_number,
                               "a container identity occurs more than once in one sample.");
            }

            auto aggregate_position = aggregates_.find(identity);
            if (aggregate_position == aggregates_.end()) {
                if (aggregates_.size() == kMaximumIdentities) {
                    return failure(
                        record.line_number,
                        "artifact contains more than 4096 distinct container identities.");
                }
                aggregate_position = aggregates_.emplace(identity, Aggregate{}).first;
            }

            const auto &memory = container.at("memory");
            const auto high_events =
                parse_event_metric(memory.at("events").at("high"), record.line_number, "high");
            if (!high_events.has_value()) {
                return std::unexpected(high_events.error());
            }
            const auto max_events =
                parse_event_metric(memory.at("events").at("max"), record.line_number, "max");
            if (!max_events.has_value()) {
                return std::unexpected(max_events.error());
            }
            const auto oom_events =
                parse_event_metric(memory.at("events").at("oom"), record.line_number, "oom");
            if (!oom_events.has_value()) {
                return std::unexpected(oom_events.error());
            }
            const auto oom_kills = parse_event_metric(memory.at("events").at("oom_kill"),
                                                      record.line_number, "oom_kill");
            if (!oom_kills.has_value()) {
                return std::unexpected(oom_kills.error());
            }

            const auto risk = container.at("assessment").at("overall_risk").get<std::string>();
            const auto coverage = container.at("assessment").at("coverage").get<std::string>();
            auto &aggregate = aggregate_position->second;
            if (aggregate.samples_seen == std::numeric_limits<std::uint32_t>::max()) {
                return failure(record.line_number,
                               "container sample count cannot be aggregated safely.");
            }
            ++aggregate.samples_seen;
            if (aggregate.first_seen_at_utc.empty()) {
                aggregate.first_seen_at_utc = captured_at;
            }
            aggregate.last_seen_at_utc = captured_at;
            if (memory.at("current_bytes").is_null() || !high_events->has_value() ||
                !max_events->has_value() || !oom_events->has_value() || !oom_kills->has_value()) {
                if (aggregate.unavailable_samples == std::numeric_limits<std::uint32_t>::max()) {
                    return failure(record.line_number,
                                   "unavailable sample count cannot be aggregated safely.");
                }
                ++aggregate.unavailable_samples;
            }

            const PreviousObservation current{.sample_sequence = sample_sequence,
                                              .captured_at_utc = captured_at,
                                              .high_events = *high_events,
                                              .max_events = *max_events,
                                              .oom_events = *oom_events,
                                              .oom_kills = *oom_kills};
            if (aggregate.previous.has_value() &&
                aggregate.previous->sample_sequence != std::numeric_limits<std::uint32_t>::max() &&
                aggregate.previous->sample_sequence + 1U == current.sample_sequence &&
                aggregate.previous->captured_at_utc < current.captured_at_utc) {
                const auto accumulated =
                    accumulate_events(*aggregate.previous, current, aggregate, record.line_number);
                if (!accumulated.has_value()) {
                    return std::unexpected(accumulated.error());
                }
            }
            aggregate.previous = current;

            if (risk_rank(risk) > risk_rank(aggregate.highest_risk)) {
                aggregate.highest_risk = risk;
            }
            if (coverage == "partial") {
                ++aggregate.partial_coverage_samples;
            }
            aggregate.last_risk = risk;
            aggregate.last_coverage = coverage;
        }
        return {};
    }

    [[nodiscard]] EvidenceInspectionSummary finish(bool incomplete) {
        summary_.incomplete = incomplete;
        for (const auto &[identity, aggregate] : aggregates_) {
            summary_.containers.push_back(
                {.container_id = identity.first,
                 .cgroup_path = identity.second,
                 .samples_seen = aggregate.samples_seen,
                 .first_seen_at_utc = aggregate.first_seen_at_utc,
                 .last_seen_at_utc = aggregate.last_seen_at_utc,
                 .unavailable_samples = aggregate.unavailable_samples,
                 .oom_kills = aggregate.oom_kills,
                 .oom_events = aggregate.oom_events,
                 .max_events = aggregate.max_events,
                 .high_events = aggregate.high_events,
                 .complete_event_interval_count = aggregate.complete_event_interval_count,
                 .reset_observation_count = aggregate.reset_observation_count,
                 .highest_risk = aggregate.highest_risk,
                 .partial_coverage_samples = aggregate.partial_coverage_samples,
                 .last_risk = aggregate.last_risk,
                 .last_coverage = aggregate.last_coverage});
        }
        return std::move(summary_);
    }

  private:
    [[nodiscard]] static std::unexpected<detail::EvidenceArtifactTraversalError>
    failure(std::uint64_t line_number, std::string detail) {
        return std::unexpected(detail::EvidenceArtifactTraversalError{
            .detail = "Line " + std::to_string(line_number) + ": " + std::move(detail),
        });
    }

    [[nodiscard]] static std::expected<std::optional<std::uint64_t>,
                                       detail::EvidenceArtifactTraversalError>
    parse_event_metric(const Json &value, std::uint64_t line_number, std::string_view name) {
        if (value.is_null()) {
            return std::optional<std::uint64_t>{};
        }
        std::uint64_t parsed{};
        if (!parse_decimal(value.get<std::string>(), parsed)) {
            return failure(line_number,
                           "validated memory.events." + std::string{name} + " is not decimal.");
        }
        return std::optional<std::uint64_t>{parsed};
    }

    [[nodiscard]] static std::expected<void, detail::EvidenceArtifactTraversalError>
    accumulate_counter(const std::optional<std::uint64_t> &previous,
                       const std::optional<std::uint64_t> &current,
                       EvidenceInspectionEventCounterSummary &summary, bool &saw_reset,
                       std::uint64_t line_number) {
        if (!previous.has_value() || !current.has_value()) {
            return {};
        }
        if (summary.compatible_interval_count == std::numeric_limits<std::uint32_t>::max()) {
            return failure(line_number, "event interval count cannot be aggregated safely.");
        }
        ++summary.compatible_interval_count;
        if (*current < *previous) {
            saw_reset = true;
            return {};
        }
        const std::uint64_t difference = *current - *previous;
        if (difference > std::numeric_limits<std::uint64_t>::max() - summary.lower_bound) {
            return failure(line_number, "event lower bound cannot be aggregated safely.");
        }
        summary.lower_bound += difference;
        return {};
    }

    [[nodiscard]] static std::expected<void, detail::EvidenceArtifactTraversalError>
    accumulate_events(const PreviousObservation &previous, const PreviousObservation &current,
                      Aggregate &aggregate, std::uint64_t line_number) {
        bool saw_reset{};
        const auto oom_kills = accumulate_counter(previous.oom_kills, current.oom_kills,
                                                  aggregate.oom_kills, saw_reset, line_number);
        if (!oom_kills.has_value()) {
            return std::unexpected(oom_kills.error());
        }
        const auto oom_events = accumulate_counter(previous.oom_events, current.oom_events,
                                                   aggregate.oom_events, saw_reset, line_number);
        if (!oom_events.has_value()) {
            return std::unexpected(oom_events.error());
        }
        const auto max_events = accumulate_counter(previous.max_events, current.max_events,
                                                   aggregate.max_events, saw_reset, line_number);
        if (!max_events.has_value()) {
            return std::unexpected(max_events.error());
        }
        const auto high_events = accumulate_counter(previous.high_events, current.high_events,
                                                    aggregate.high_events, saw_reset, line_number);
        if (!high_events.has_value()) {
            return std::unexpected(high_events.error());
        }
        if (previous.high_events.has_value() && current.high_events.has_value() &&
            previous.max_events.has_value() && current.max_events.has_value() &&
            previous.oom_events.has_value() && current.oom_events.has_value() &&
            previous.oom_kills.has_value() && current.oom_kills.has_value()) {
            if (aggregate.complete_event_interval_count ==
                std::numeric_limits<std::uint32_t>::max()) {
                return failure(line_number,
                               "complete event interval count cannot be aggregated safely.");
            }
            ++aggregate.complete_event_interval_count;
        }
        if (saw_reset) {
            if (aggregate.reset_observation_count == std::numeric_limits<std::uint32_t>::max()) {
                return failure(line_number, "reset observation count cannot be aggregated safely.");
            }
            ++aggregate.reset_observation_count;
        }
        return {};
    }

    EvidenceInspectionSummary summary_;
    std::map<ContainerIdentity, Aggregate> aggregates_;
};

} // namespace

std::expected<EvidenceInspectionSummary, EvidenceInspectionError>
inspect_evidence_artifact(const std::filesystem::path &path) {
    InspectionSink sink{path};
    const auto traversal = detail::traverse_evidence_artifact(path, sink);
    if (!traversal.has_value()) {
        return std::unexpected(EvidenceInspectionError{.detail = traversal.error().detail});
    }
    return sink.finish(traversal->incomplete);
}

} // namespace memoptima

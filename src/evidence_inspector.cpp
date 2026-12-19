#include <memoptima/evidence_inspector.hpp>

#include <memoptima/evidence/evidence_artifact_stream.hpp>

#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace memoptima {
namespace {

#if defined(INCLUDE_NLOHMANN_JSON_HPP_) || defined(INCLUDE_NLOHMANN_JSON_FWD_HPP_) ||              \
    defined(MEMOPTIMA_PRIVATE_EVIDENCE_ARTIFACT_READER)
#error "Evidence consumers must use the typed ArtifactSink stream, not JSON or the private reader."
#endif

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
    std::optional<PreviousObservation> previous;
};

class InspectionSink final : public evidence::ArtifactSink {
  private:
    using ContainerIdentity = evidence::ContainerIdentity;
    static constexpr std::size_t kMaximumIdentities = 4096;

  public:
    bool accepts_schema_v2() const noexcept override { return true; }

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

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &start) override {
        summary_.schema_version = start.schema_version;
        if (start.schema_version == 2)
            summary_.schema_v2.emplace();
        summary_.application_version = start.application_version;
        summary_.requested_sample_count = start.requested_sample_count;
        summary_.requested_interval_ms = std::to_string(start.requested_interval_ms);
        return {};
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSample &sample) override {
        ++summary_.completed_sample_count;
        const auto &captured_at = sample.captured_at_utc;
        if (summary_.first_capture_at_utc.empty()) {
            summary_.first_capture_at_utc = captured_at;
        }
        summary_.last_capture_at_utc = captured_at;
        summary_.discovery_warning_count += sample.discovery_warning_count;

        if (sample.skipped_container_count >
            std::numeric_limits<std::uint64_t>::max() - summary_.skipped_container_count) {
            return failure(sample.line_number,
                           "skipped container count cannot be aggregated safely.");
        }
        summary_.skipped_container_count += sample.skipped_container_count;

        if (summary_.schema_v2.has_value()) {
            if (!sample.invalid_container_id_entry_count.has_value() ||
                !sample.container_limit_omitted_entry_count.has_value())
                return failure(sample.line_number, "missing schema-v2 scan counts.");
            // Both nonnegative subtotals are bounded by the checked combined total above.
            summary_.schema_v2->invalid_container_id_entry_count +=
                *sample.invalid_container_id_entry_count;
            summary_.schema_v2->container_limit_omitted_entry_count +=
                *sample.container_limit_omitted_entry_count;
        }

        std::set<ContainerIdentity> sample_identities;
        for (const auto &container : sample.containers) {
            const ContainerIdentity &identity = container.identity;
            if (!sample_identities.insert(identity).second) {
                return failure(sample.line_number,
                               "a container identity occurs more than once in one sample.");
            }

            auto aggregate_position = aggregates_.find(identity);
            if (aggregate_position == aggregates_.end()) {
                if (aggregates_.size() == kMaximumIdentities) {
                    return failure(
                        sample.line_number,
                        "artifact contains more than 4096 distinct container identities.");
                }
                aggregate_position = aggregates_.emplace(identity, Aggregate{}).first;
            }

            auto &aggregate = aggregate_position->second;
            if (aggregate.samples_seen == std::numeric_limits<std::uint32_t>::max()) {
                return failure(sample.line_number,
                               "container sample count cannot be aggregated safely.");
            }
            ++aggregate.samples_seen;
            if (summary_.schema_v2.has_value()) {
                if (!container.schema_v2_memory.has_value())
                    return failure(sample.line_number, "missing schema-v2 memory signals.");
                const auto &signals = container.schema_v2_memory->signals;
                // At most 4096 identities times UINT32_MAX observations fit in uint64_t.
                for (std::size_t i = 0; i < signals.size(); ++i) {
                    auto &counts = summary_.schema_v2->signals[i];
                    if (std::holds_alternative<evidence::ArtifactMemoryMetricNotExposed>(
                            signals[i]))
                        ++counts.not_exposed;
                    else if (std::holds_alternative<evidence::ArtifactMemoryMetricUnavailable>(
                                 signals[i]))
                        ++counts.unavailable;
                    else
                        ++counts.observed;
                }
            }
            if (aggregate.first_seen_at_utc.empty()) {
                aggregate.first_seen_at_utc = captured_at;
            }
            aggregate.last_seen_at_utc = captured_at;
            if (!container.current_memory_bytes.has_value() || !container.high_events.has_value() ||
                !container.max_events.has_value() || !container.oom_events.has_value() ||
                !container.oom_kills.has_value()) {
                if (aggregate.unavailable_samples == std::numeric_limits<std::uint32_t>::max()) {
                    return failure(sample.line_number,
                                   "unavailable sample count cannot be aggregated safely.");
                }
                ++aggregate.unavailable_samples;
            }

            const PreviousObservation current{.sample_sequence = sample.sequence,
                                              .captured_at_utc = captured_at,
                                              .high_events = container.high_events,
                                              .max_events = container.max_events,
                                              .oom_events = container.oom_events,
                                              .oom_kills = container.oom_kills};
            if (aggregate.previous.has_value() &&
                aggregate.previous->sample_sequence != std::numeric_limits<std::uint32_t>::max() &&
                aggregate.previous->sample_sequence + 1U == current.sample_sequence &&
                aggregate.previous->captured_at_utc < current.captured_at_utc) {
                const auto accumulated =
                    accumulate_events(*aggregate.previous, current, aggregate, sample.line_number);
                if (!accumulated.has_value()) {
                    return std::unexpected(accumulated.error());
                }
            }
            aggregate.previous = current;
        }
        return {};
    }

    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionEnd &end) override {
        summary_.terminal_outcome = outcome_name(end.outcome);
        return {};
    }

    [[nodiscard]] EvidenceInspectionSummary finish(bool incomplete) {
        summary_.incomplete = incomplete;
        for (const auto &[identity, aggregate] : aggregates_) {
            summary_.containers.push_back(
                {.container_id = identity.container_id,
                 .cgroup_path = identity.cgroup_path,
                 .samples_seen = aggregate.samples_seen,
                 .first_seen_at_utc = aggregate.first_seen_at_utc,
                 .last_seen_at_utc = aggregate.last_seen_at_utc,
                 .unavailable_samples = aggregate.unavailable_samples,
                 .oom_kills = aggregate.oom_kills,
                 .oom_events = aggregate.oom_events,
                 .max_events = aggregate.max_events,
                 .high_events = aggregate.high_events,
                 .complete_event_interval_count = aggregate.complete_event_interval_count,
                 .reset_observation_count = aggregate.reset_observation_count});
        }
        return std::move(summary_);
    }

  private:
    [[nodiscard]] static std::unexpected<evidence::ArtifactTraversalError>
    failure(std::uint64_t line_number, std::string detail) {
        return std::unexpected(evidence::ArtifactTraversalError{
            .detail = "Line " + std::to_string(line_number) + ": " + std::move(detail),
        });
    }

    [[nodiscard]] static std::expected<void, evidence::ArtifactTraversalError>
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
        const std::uint64_t contribution = *current < *previous ? *current : *current - *previous;
        if (*current < *previous) {
            saw_reset = true;
        }
        if (contribution > std::numeric_limits<std::uint64_t>::max() - summary.lower_bound) {
            return failure(line_number, "event lower bound cannot be aggregated safely.");
        }
        summary.lower_bound += contribution;
        return {};
    }

    [[nodiscard]] static std::expected<void, evidence::ArtifactTraversalError>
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

    [[nodiscard]] static std::string outcome_name(const evidence::ArtifactSessionOutcome outcome) {
        switch (outcome) {
        case evidence::ArtifactSessionOutcome::completed:
            return "completed";
        case evidence::ArtifactSessionOutcome::interrupted:
            return "interrupted";
        case evidence::ArtifactSessionOutcome::failed:
            return "failed";
        }
        return "failed";
    }

    EvidenceInspectionSummary summary_;
    std::map<ContainerIdentity, Aggregate> aggregates_;
};

} // namespace

std::expected<EvidenceInspectionSummary, EvidenceInspectionError>
inspect_evidence_artifact(const std::filesystem::path &path) {
    InspectionSink sink{path};
    const auto traversal = evidence::traverse_artifact(path, sink);
    if (!traversal.has_value()) {
        return std::unexpected(EvidenceInspectionError{.detail = traversal.error().detail});
    }
    return sink.finish(traversal->incomplete);
}

} // namespace memoptima

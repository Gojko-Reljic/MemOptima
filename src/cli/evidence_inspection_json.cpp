#include "cli/evidence_inspection_json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <tuple>

namespace memoptima::cli {
namespace {
using Metric = artifact::ArtifactMemoryMetric;
using Row = EvidenceInspectionContainerSummary;

// Freeze the report order independently of the underlying enum values.
constexpr std::array kMetrics{
    Metric::current_bytes,
    Metric::min_bytes,
    Metric::low_bytes,
    Metric::high_bytes,
    Metric::max_bytes,
    Metric::peak_bytes,
    Metric::events_low,
    Metric::events_high,
    Metric::events_max,
    Metric::events_oom,
    Metric::events_oom_kill,
    Metric::events_oom_group_kill,
    Metric::events_local_low,
    Metric::events_local_high,
    Metric::events_local_max,
    Metric::events_local_oom,
    Metric::events_local_oom_kill,
    Metric::events_local_oom_group_kill,
    Metric::stat_anonymous_bytes,
    Metric::stat_file_backed_bytes,
    Metric::stat_inactive_file_bytes,
    Metric::stat_active_file_bytes,
    Metric::stat_shmem_bytes,
    Metric::stat_file_dirty_bytes,
    Metric::stat_file_writeback_bytes,
    Metric::stat_workingset_refault_anon,
    Metric::stat_workingset_refault_file,
    Metric::stat_pgmajfault,
    Metric::swap_current_bytes,
    Metric::swap_high_bytes,
    Metric::swap_max_bytes,
    Metric::swap_peak_bytes,
    Metric::swap_events_high,
    Metric::swap_events_max,
    Metric::swap_events_fail,
    Metric::psi_some,
    Metric::psi_full,
};
static_assert(kMetrics.size() == 37 &&
              kMetrics.size() == EvidenceInspectionSummaryV2{}.signals.size());

bool valid_time(std::string_view text) noexcept {
    constexpr std::string_view pattern = "####-##-##T##:##:##.###Z";
    if (text.size() != pattern.size()) {
        return false;
    }
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '#' ? (text[i] < '0' || text[i] > '9') : text[i] != pattern[i]) {
            return false;
        }
    }
    const auto pair = [text](std::size_t i) noexcept {
        return static_cast<unsigned>((text[i] - '0') * 10 + (text[i + 1] - '0'));
    };
    const auto year = static_cast<int>(pair(0) * 100 + pair(2));
    const auto date =
        std::chrono::year{year} / std::chrono::month{pair(5)} / std::chrono::day{pair(8)};
    return date.ok() && pair(11) < 24 && pair(14) < 60 && pair(17) < 60;
}

bool valid_interval(std::string_view value) noexcept {
    if (value.empty() || value.size() > 20 || (value.size() > 1 && value.front() == '0')) {
        return false;
    }
    std::uint64_t ms{};
    const auto end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), value.data() + value.size(), ms);
    return result.ec == std::errc{} && result.ptr == end;
}

bool valid_session(const EvidenceInspectionSummary &s) noexcept {
    if (s.artifact_path.native().size() > 4095 || s.containers.size() > 4096 ||
        (s.schema_version != 1 && s.schema_version != 2) ||
        s.schema_v2.has_value() != (s.schema_version == 2) || s.application_version.empty() ||
        s.application_version.size() > 64 ||
        !std::ranges::all_of(s.application_version,
                             [](unsigned char c) { return c >= 32 && c <= 126; }) ||
        !valid_interval(s.requested_interval_ms) || !s.requested_sample_count ||
        s.completed_sample_count > s.requested_sample_count) {
        return false;
    }
    if (s.completed_sample_count == 0) {
        if (!s.first_capture_at_utc.empty() || !s.last_capture_at_utc.empty() ||
            !s.containers.empty() || s.skipped_container_count || s.discovery_warning_count) {
            return false;
        }
    } else if (!valid_time(s.first_capture_at_utc) || !valid_time(s.last_capture_at_utc) ||
               (s.completed_sample_count == 1 && s.first_capture_at_utc != s.last_capture_at_utc)) {
        return false;
    }
    if (s.incomplete) {
        return s.terminal_outcome.empty();
    }
    return s.terminal_outcome == "interrupted" || s.terminal_outcome == "failed" ||
           (s.terminal_outcome == "completed" &&
            s.completed_sample_count == s.requested_sample_count);
}

bool valid_row(const Row &r, const Row *previous, std::uint32_t samples) noexcept {
    if (r.container_id.size() != 64 ||
        r.container_id.find_first_not_of("0123456789abcdef") != std::string::npos ||
        r.cgroup_path.size() > 4096 || !r.samples_seen || r.samples_seen > samples ||
        r.unavailable_samples > r.samples_seen || !valid_time(r.first_seen_at_utc) ||
        !valid_time(r.last_seen_at_utc) ||
        (r.samples_seen == 1 && r.first_seen_at_utc != r.last_seen_at_utc)) {
        return false;
    }
    if (previous && std::tie(previous->container_id, previous->cgroup_path) >=
                        std::tie(r.container_id, r.cgroup_path)) {
        return false;
    }
    std::uint64_t supports{};
    for (const auto *counter : {&r.oom_kills, &r.oom_events, &r.max_events, &r.high_events}) {
        const auto count = counter->compatible_interval_count;
        if (count >= r.samples_seen || count < r.complete_event_interval_count ||
            (!count && counter->lower_bound)) {
            return false;
        }
        supports += count;
    }
    return r.reset_observation_count < r.samples_seen && r.reset_observation_count <= supports;
}

void nullable_text(JsonWriter &w, JsonKey key, std::string_view value) noexcept {
    w.key(key);
    if (value.empty()) {
        w.null();
    } else {
        w.string(value);
    }
}

void counter(JsonWriter &w, JsonKey key,
             const EvidenceInspectionEventCounterSummary &value) noexcept {
    w.key(key);
    w.begin_object();
    w.key("lower_bound");
    if (value.has_interval_evidence()) {
        w.decimal_string(value.lower_bound);
    } else {
        w.null();
    }
    w.key("compatible_interval_count");
    w.integer(value.compatible_interval_count);
    w.end_object();
}

void write_row(JsonWriter &w, const Row &r) noexcept {
    w.begin_object();
    w.key("container_id");
    w.string(r.container_id);
    w.key("cgroup_path");
    w.string(r.cgroup_path);
    w.key("samples_seen");
    w.integer(r.samples_seen);
    w.key("first_seen_at_utc");
    w.string(r.first_seen_at_utc);
    w.key("last_seen_at_utc");
    w.string(r.last_seen_at_utc);
    w.key("unavailable_samples");
    w.integer(r.unavailable_samples);
    counter(w, "oom_kills", r.oom_kills);
    counter(w, "oom_events", r.oom_events);
    counter(w, "max_events", r.max_events);
    counter(w, "high_events", r.high_events);
    w.key("complete_event_interval_count");
    w.integer(r.complete_event_interval_count);
    w.key("reset_observation_count");
    w.integer(r.reset_observation_count);
    w.end_object();
}

void write_coverage(JsonWriter &w, const EvidenceInspectionSummary &s,
                    std::uint64_t total) noexcept {
    w.key("schema_v2");
    if (!s.schema_v2) {
        return w.null();
    }
    const auto &v = *s.schema_v2;
    if (v.invalid_container_id_entry_count > s.skipped_container_count ||
        v.container_limit_omitted_entry_count !=
            s.skipped_container_count - v.invalid_container_id_entry_count) {
        return w.reject();
    }
    w.begin_object();
    w.key("invalid_container_id_entry_count");
    w.decimal_string(v.invalid_container_id_entry_count);
    w.key("container_limit_omitted_entry_count");
    w.decimal_string(v.container_limit_omitted_entry_count);
    w.key("signals");
    w.begin_array();
    for (auto metric : kMetrics) {
        if (!w.ok()) {
            return;
        }
        const auto &c = v.signals[static_cast<std::size_t>(metric)];
        // Subtract from the known total so malformed U64 counts cannot wrap.
        if (c.observed > total || c.not_exposed > total - c.observed ||
            c.unavailable != total - c.observed - c.not_exposed) {
            return w.reject();
        }
        w.begin_object();
        w.key("metric");
        w.string(artifact::artifact_memory_metric_name(metric));
        w.key("observed");
        w.decimal_string(c.observed);
        w.key("not_exposed");
        w.decimal_string(c.not_exposed);
        w.key("unavailable");
        w.decimal_string(c.unavailable);
        w.end_object();
    }
    w.end_array();
    w.end_object();
}

void render(JsonWriter &w, const EvidenceInspectionSummary &s) noexcept {
    if (!valid_session(s)) {
        return w.reject();
    }
    w.key("artifact_path");
    w.path(s.artifact_path.native());
    w.key("artifact_schema_version");
    w.integer(s.schema_version);
    w.key("producer_application_version");
    w.string(s.application_version);
    w.key("requested_sample_count");
    w.integer(s.requested_sample_count);
    w.key("requested_interval_ms");
    w.string(s.requested_interval_ms);
    w.key("completed_sample_count");
    w.integer(s.completed_sample_count);
    nullable_text(w, "first_capture_at_utc", s.first_capture_at_utc);
    nullable_text(w, "last_capture_at_utc", s.last_capture_at_utc);
    w.key("discovery_warning_count");
    w.decimal_string(s.discovery_warning_count);
    w.key("skipped_container_count");
    w.decimal_string(s.skipped_container_count);
    w.key("incomplete");
    w.boolean(s.incomplete);
    nullable_text(w, "terminal_outcome", s.terminal_outcome);
    w.key("containers");
    w.begin_array();
    const Row *previous = nullptr;
    std::uint64_t total{};
    for (const auto &row : s.containers) {
        if (!w.ok()) {
            return;
        }
        if (!valid_row(row, previous, s.completed_sample_count)) {
            return w.reject();
        }
        write_row(w, row);
        previous = &row;
        total += row.samples_seen; // At most 4096 U32 counts.
    }
    w.end_array();
    write_coverage(w, s, total);
}
} // namespace

JsonWriter::Result write_evidence_inspection_json(std::ostream &out,
                                                  const EvidenceInspectionSummary &summary,
                                                  std::uint64_t limit) noexcept {
    return JsonWriter::write(out, ReportKind::evidence_inspection,
                             std::min(limit, kInspectionJsonLimit),
                             [&summary](JsonWriter &w) noexcept { render(w, summary); });
}
} // namespace memoptima::cli

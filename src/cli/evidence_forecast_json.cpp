#include "cli/evidence_forecast_json.hpp"

#include <memoptima/application_info.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace memoptima::cli {
namespace {
using Status = forecast::EvidenceForecastStatus;
static_assert(std::numeric_limits<std::chrono::milliseconds::rep>::is_signed &&
              std::numeric_limits<std::chrono::milliseconds::rep>::digits == 63);

std::string_view status_token(Status status) noexcept {
    switch (status) {
    case Status::available:
        return "available";
    case Status::not_applicable_unlimited_memory_max:
        return "not_applicable_unlimited_memory_max";
    case Status::unavailable_container_not_observed_continuously:
        return "unavailable_container_not_observed_continuously";
    case Status::unavailable_current_memory:
        return "unavailable_current_memory";
    case Status::unavailable_memory_max:
        return "unavailable_memory_max";
    case Status::unavailable_invalid_timestamp:
        return "unavailable_invalid_timestamp";
    case Status::unavailable_insufficient_observations:
        return "unavailable_insufficient_observations";
    case Status::unavailable_insufficient_observation_window:
        return "unavailable_insufficient_observation_window";
    case Status::unavailable_non_increasing_timestamps:
        return "unavailable_non_increasing_timestamps";
    case Status::unavailable_unstable_memory_max:
        return "unavailable_unstable_memory_max";
    case Status::unavailable_already_at_or_above_memory_max:
        return "unavailable_already_at_or_above_memory_max";
    case Status::unavailable_non_positive_growth:
        return "unavailable_non_positive_growth";
    case Status::unavailable_time_to_limit_out_of_range:
        return "unavailable_time_to_limit_out_of_range";
    case Status::unavailable_numeric_result:
        return "unavailable_numeric_result";
    }
    return {};
}

bool valid_version(std::string_view value) noexcept {
    if (value.empty() || value.size() > 64) {
        return false;
    }
    int dots = 0;
    bool digit = false;
    for (char c : value) {
        if (c == '.' && digit) {
            ++dots;
            digit = false;
        } else if (c >= '0' && c <= '9') {
            digit = true;
        } else {
            return false;
        }
    }
    return digit && (dots == 2 || dots == 3);
}

bool valid_row(const forecast::ContainerEvidenceForecast &row, std::uint32_t samples,
               std::string_view previous) noexcept {
    const auto &id = row.container_id;
    if (id.size() != 64 || id <= previous ||
        id.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return false;
    }
    const auto count = row.observed_sample_count;
    const bool discontinuous =
        row.status == Status::unavailable_container_not_observed_continuously;
    if (count == 0 || count > samples || (count < samples) != discontinuous) {
        return false;
    }
    const auto &growth = row.growth_bytes_per_second;
    const auto &duration = row.estimated_time_to_memory_max;
    if (row.status != Status::available) {
        return !growth && !duration;
    }
    return count >= 3 && growth && std::isfinite(*growth) && *growth > 0 && duration &&
           duration->count() >= 0;
}

void render(JsonWriter &writer, const forecast::EvidenceForecastSummary &summary) noexcept {
    const auto &path = summary.artifact_path.native();
    if (path.size() > 4095 || summary.containers.size() > kForecastMaxRows) {
        return writer.reject();
    }
    writer.key("artifact_path");
    writer.path(path);
    writer.key("incomplete");
    writer.boolean(summary.incomplete);
    writer.key("sample_count");
    writer.integer(summary.sample_count);
    writer.key("containers");
    writer.begin_array();
    std::string_view previous;
    for (const auto &row : summary.containers) {
        if (!writer.ok()) {
            return;
        }
        const auto token = status_token(row.status);
        if (token.empty() || !valid_row(row, summary.sample_count, previous)) {
            return writer.reject();
        }
        previous = row.container_id;
        writer.begin_object();
        writer.key("container_id");
        writer.string(row.container_id);
        writer.key("observed_sample_count");
        writer.integer(row.observed_sample_count);
        writer.key("status");
        writer.string(token);
        writer.key("growth_bytes_per_second");
        if (row.growth_bytes_per_second) {
            writer.number(*row.growth_bytes_per_second);
        } else {
            writer.null();
        }
        writer.key("estimated_time_to_memory_max_ms");
        if (row.estimated_time_to_memory_max) {
            writer.decimal_string(row.estimated_time_to_memory_max->count());
        } else {
            writer.null();
        }
        writer.end_object();
    }
    writer.end_array();
}
} // namespace

JsonWriter::Result write_evidence_forecast_json(std::ostream &out,
                                                const forecast::EvidenceForecastSummary &summary,
                                                std::uint64_t limit) noexcept {
    if (!valid_version(version())) {
        return std::unexpected(JsonError::encoding);
    }
    return JsonWriter::write(out, ReportKind::evidence_forecast,
                             std::min(limit, kForecastJsonLimit),
                             [&summary](JsonWriter &writer) noexcept { render(writer, summary); });
}
} // namespace memoptima::cli

#include <memoptima/forecast_evaluation/forecast_evaluation_analyzer.hpp>

#include <memoptima/sampling/output_contract.hpp>

#include "forecast_evaluation/evaluated_metrics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace memoptima::forecast_evaluation::detail {

std::expected<std::optional<EvaluatedMetrics>, ForecastEvaluationAnalyzerError>
evaluated_metrics(const ForecastEvaluationRow &row) {
    if (row.status != ForecastEvaluationStatus::evaluated) {
        return std::optional<EvaluatedMetrics>{};
    }
    if (!row.mean_absolute_error_bytes || !row.mean_persistence_absolute_error_bytes ||
        !row.mean_signed_error_bytes || !row.relative_mean_absolute_error) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail = "An evaluated forecast row is missing required metrics."});
    }
    return EvaluatedMetrics{
        .mean_absolute_error_bytes = *row.mean_absolute_error_bytes,
        .mean_persistence_absolute_error_bytes = *row.mean_persistence_absolute_error_bytes,
        .mean_signed_error_bytes = *row.mean_signed_error_bytes,
        .relative_mean_absolute_error = *row.relative_mean_absolute_error,
    };
}

} // namespace memoptima::forecast_evaluation::detail

namespace memoptima::forecast_evaluation {
namespace {
constexpr std::size_t kMaximumActiveEpochs = 1024U;
constexpr std::size_t kMaximumResultEpochs = 4096U;
constexpr std::size_t kMaximumOriginsPerEpoch = 256U;
constexpr std::uint64_t kMinimumHistoryObservations = 3U;
constexpr auto kMinimumHistoryWindow = std::chrono::seconds{10};
constexpr long double kRelativeErrorDenominatorFloor = 1'048'576.0L;
constexpr long double kMinimumSkillRatio = 1e-6L;

[[nodiscard]] std::chrono::milliseconds elapsed(ForecastEvaluationTimePoint from,
                                                ForecastEvaluationTimePoint to) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(to - from);
}

[[nodiscard]] std::chrono::milliseconds holdout_tolerance(std::uint64_t interval_ms,
                                                          std::chrono::milliseconds horizon) {
    return std::min(std::chrono::milliseconds{interval_ms / 2U}, horizon / 10);
}

[[nodiscard]] bool
horizon_is_aligned_with_nominal_interval(const std::uint64_t interval_ms,
                                         const std::chrono::milliseconds horizon) {
    const auto horizon_ms = static_cast<std::uint64_t>(horizon.count());
    if (horizon_ms < interval_ms) {
        return false;
    }
    const auto tolerance =
        static_cast<std::uint64_t>(holdout_tolerance(interval_ms, horizon).count());
    const auto remainder = horizon_ms % interval_ms;
    return remainder <= tolerance || (remainder != 0U && interval_ms - remainder <= tolerance);
}

[[nodiscard]] constexpr std::uint64_t maximum_duration_milliseconds() {
    return static_cast<std::uint64_t>(std::numeric_limits<std::chrono::milliseconds::rep>::max());
}

[[nodiscard]] std::chrono::milliseconds absolute_duration(std::chrono::milliseconds value) {
    return value < std::chrono::milliseconds::zero() ? -value : value;
}

void apply_incomplete_session_exclusion(ForecastEvaluationRow &row) {
    if (row.status == ForecastEvaluationStatus::excluded_incomplete_session) {
        return;
    }
    row.underlying_status = row.status;
    row.status = ForecastEvaluationStatus::excluded_incomplete_session;
    row.origin_count = 0U;
    row.mean_absolute_error_bytes = std::nullopt;
    row.mean_persistence_absolute_error_bytes = std::nullopt;
    row.mean_signed_error_bytes = std::nullopt;
    row.relative_mean_absolute_error = std::nullopt;
}
} // namespace

ForecastEvaluationAnalyzer::ForecastEvaluationAnalyzer(
    std::vector<ForecastEvaluationHorizon> horizons)
    : horizons_(std::move(horizons)) {
    std::ranges::sort(horizons_, {}, &ForecastEvaluationHorizon::duration);
    horizons_.erase(std::unique(horizons_.begin(), horizons_.end(),
                                [](const auto &left, const auto &right) {
                                    return left.duration == right.duration;
                                }),
                    horizons_.end());
    if (horizons_.empty()) {
        horizons_ = default_horizons();
    }
}

std::vector<ForecastEvaluationHorizon> ForecastEvaluationAnalyzer::default_horizons() {
    using namespace std::chrono_literals;
    return {{.duration = 1min}, {.duration = 5min}, {.duration = 15min}, {.duration = 1h}};
}

std::expected<void, ForecastEvaluationAnalyzerError>
ForecastEvaluationAnalyzer::begin_session(const SessionStart &start) {
    if (state_ != State::between_sessions || start.requested_interval_ms == 0U ||
        start.requested_interval_ms > maximum_duration_milliseconds()) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail =
                "A session requires a representable positive interval and can begin only between "
                "sessions."});
    }
    session_interval_ms_ = start.requested_interval_ms;
    current_session_row_indices_.clear();
    state_ = State::in_session;
    return {};
}

std::expected<void, ForecastEvaluationAnalyzerError>
ForecastEvaluationAnalyzer::begin_sample(const SampleStart &sample) {
    if (state_ != State::in_session) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail = "A sample can begin only in an open session with no open sample."});
    }
    sample_time_ = sample.captured_at;
    sample_identities_.clear();
    state_ = State::in_sample;
    return {};
}

void ForecastEvaluationAnalyzer::start_epoch(const ContainerIdentity &identity,
                                             const std::uint64_t current_memory_bytes) {
    const auto [next, inserted] = next_epoch_indices_.try_emplace(identity, 1U);
    Epoch epoch{.identity = identity,
                .index = next->second,
                .history = {},
                .range = {.first = sample_time_, .latest = sample_time_},
                .observation_count = 0U,
                .candidate_count = 0U,
                .decimation_stride = 1U,
                .contains_incomplete_session = false,
                .observed_in_session = false,
                .origins = {},
                .holdouts = {}};
    ++next->second;
    append_observation(epoch, current_memory_bytes);
    active_epochs_.emplace(epoch.identity, std::move(epoch));
}

void ForecastEvaluationAnalyzer::append_observation(Epoch &epoch,
                                                    std::uint64_t current_memory_bytes) {
    epoch.history.add({.captured_at = sample_time_, .current_memory_bytes = current_memory_bytes});
    epoch.range.latest = sample_time_;
    ++epoch.observation_count;
}

void ForecastEvaluationAnalyzer::update_holdouts(Epoch &epoch, std::uint64_t current_memory_bytes) {
    for (std::size_t origin_index{}; origin_index < epoch.origins.size(); ++origin_index) {
        Origin &origin = epoch.origins[origin_index];
        const auto actual_elapsed = elapsed(origin.captured_at, sample_time_);
        if (actual_elapsed <= std::chrono::milliseconds::zero()) {
            continue;
        }
        for (std::size_t index = 0U; index < horizons_.size(); ++index) {
            const auto horizon = horizons_[index].duration;
            if (horizon < std::chrono::milliseconds{session_interval_ms_}) {
                continue;
            }
            const auto tolerance = holdout_tolerance(session_interval_ms_, horizon);
            const auto distance = absolute_duration(actual_elapsed - horizon);
            if (distance > tolerance) {
                continue;
            }
            const Holdout candidate{.captured_at = sample_time_,
                                    .actual_memory_bytes = current_memory_bytes};
            std::optional<Holdout> &holdout = holdout_slot(epoch, origin_index, index);
            if (!holdout) {
                holdout = candidate;
                continue;
            }
            const auto previous_distance =
                absolute_duration((holdout->captured_at - origin.captured_at) - horizon);
            const auto candidate_distance =
                absolute_duration((candidate.captured_at - origin.captured_at) - horizon);
            if (candidate_distance < previous_distance ||
                (candidate_distance == previous_distance &&
                 candidate.captured_at < holdout->captured_at)) {
                holdout = candidate;
            }
        }
    }
}

void ForecastEvaluationAnalyzer::compact_origins(Epoch &epoch) {
    const std::uint64_t next_stride = epoch.decimation_stride * 2U;
    std::size_t retained_count{};
    for (std::size_t origin_index{}; origin_index < epoch.origins.size(); ++origin_index) {
        if (epoch.origins[origin_index].candidate_index % next_stride != 0U) {
            continue;
        }
        if (retained_count != origin_index) {
            epoch.origins[retained_count] = epoch.origins[origin_index];
            for (std::size_t horizon_index{}; horizon_index < horizons_.size(); ++horizon_index) {
                holdout_slot(epoch, retained_count, horizon_index) =
                    holdout_slot(epoch, origin_index, horizon_index);
            }
        }
        ++retained_count;
    }
    epoch.origins.resize(retained_count);
    epoch.holdouts.resize(retained_count * horizons_.size());
    epoch.decimation_stride = next_stride;
}

void ForecastEvaluationAnalyzer::reserve_origin_slots(Epoch &epoch,
                                                      std::size_t required_origin_count) {
    if (required_origin_count > kMaximumOriginsPerEpoch) {
        throw std::length_error("The forecast evaluation origin limit was reached.");
    }
    if (epoch.origins.capacity() >= required_origin_count &&
        epoch.holdouts.capacity() >= required_origin_count * horizons_.size()) {
        return;
    }

    const std::size_t current_capacity =
        std::max(epoch.origins.capacity(), epoch.holdouts.capacity() / horizons_.size());
    const std::size_t capacity =
        std::min(kMaximumOriginsPerEpoch, std::max(required_origin_count, current_capacity * 2U));
    epoch.origins.reserve(capacity);
    epoch.holdouts.reserve(capacity * horizons_.size());
}

std::optional<ForecastEvaluationAnalyzer::Holdout> &
ForecastEvaluationAnalyzer::holdout_slot(Epoch &epoch, const std::size_t origin_index,
                                         const std::size_t horizon_index) {
    return epoch.holdouts[origin_index * horizons_.size() + horizon_index];
}

const std::optional<ForecastEvaluationAnalyzer::Holdout> &
ForecastEvaluationAnalyzer::holdout_slot(const Epoch &epoch, const std::size_t origin_index,
                                         const std::size_t horizon_index) const {
    return epoch.holdouts[origin_index * horizons_.size() + horizon_index];
}

void ForecastEvaluationAnalyzer::retain_origin_if_eligible(Epoch &epoch,
                                                           std::uint64_t current_memory_bytes) {
    if (epoch.observation_count < kMinimumHistoryObservations ||
        elapsed(epoch.range.first, epoch.range.latest) < kMinimumHistoryWindow) {
        return;
    }
    const auto candidate_index = epoch.candidate_count++;
    if (candidate_index % epoch.decimation_stride != 0U) {
        return;
    }
    if (epoch.origins.size() == kMaximumOriginsPerEpoch) {
        compact_origins(epoch);
        if (candidate_index % epoch.decimation_stride != 0U) {
            return;
        }
    }
    reserve_origin_slots(epoch, epoch.origins.size() + 1U);
    epoch.origins.push_back({.candidate_index = candidate_index,
                             .captured_at = sample_time_,
                             .current_memory_bytes = current_memory_bytes,
                             .model = epoch.history.finish()});
    epoch.holdouts.resize(epoch.origins.size() * horizons_.size());
}

void ForecastEvaluationAnalyzer::append_epoch_rows(
    const Epoch &epoch, const ForecastEvaluationStatus epoch_status,
    const std::optional<ForecastEvaluationClosureReason> closure_reason) {
    const auto row_limit = kMaximumResultEpochs * horizons_.size();
    if (rows_.size() >= row_limit) {
        throw std::length_error("The forecast evaluation result row limit was reached.");
    }
    if (epoch_status != ForecastEvaluationStatus::evaluated) {
        rows_.push_back({.identity = epoch.identity,
                         .epoch_index = epoch.index,
                         .horizon = std::nullopt,
                         .origin_count = 0U,
                         .status = epoch_status,
                         .underlying_status = std::nullopt,
                         .closure_reason = closure_reason,
                         .mean_absolute_error_bytes = std::nullopt,
                         .mean_persistence_absolute_error_bytes = std::nullopt,
                         .mean_signed_error_bytes = std::nullopt,
                         .relative_mean_absolute_error = std::nullopt});
        if (epoch.contains_incomplete_session) {
            apply_incomplete_session_exclusion(rows_.back());
        }
        current_session_row_indices_.push_back(rows_.size() - 1U);
        return;
    }
    for (std::size_t index = 0U; index < horizons_.size(); ++index) {
        const auto horizon = horizons_[index].duration;
        ForecastEvaluationRow row{.identity = epoch.identity,
                                  .epoch_index = epoch.index,
                                  .horizon = horizon,
                                  .origin_count = 0U,
                                  .status = ForecastEvaluationStatus::evaluated,
                                  .underlying_status = std::nullopt,
                                  .closure_reason = closure_reason,
                                  .mean_absolute_error_bytes = std::nullopt,
                                  .mean_persistence_absolute_error_bytes = std::nullopt,
                                  .mean_signed_error_bytes = std::nullopt,
                                  .relative_mean_absolute_error = std::nullopt};
        if (horizon < std::chrono::milliseconds{session_interval_ms_}) {
            row.status = ForecastEvaluationStatus::horizon_below_sampling_interval;
            if (epoch.contains_incomplete_session) {
                apply_incomplete_session_exclusion(row);
            }
            rows_.push_back(std::move(row));
            current_session_row_indices_.push_back(rows_.size() - 1U);
            continue;
        }
        long double absolute_error{};
        long double persistence_error{};
        long double signed_error{};
        long double relative_denominator{};
        bool numeric_failure{};
        for (std::size_t origin_index{}; origin_index < epoch.origins.size(); ++origin_index) {
            const Origin &origin = epoch.origins[origin_index];
            const std::optional<Holdout> &holdout = holdout_slot(epoch, origin_index, index);
            if (!holdout) {
                continue;
            }
            const auto projection =
                origin.model.project_after(elapsed(origin.captured_at, holdout->captured_at));
            const std::optional<std::uint64_t> projected_memory_bytes =
                projection.current_memory_bytes;
            if (!projected_memory_bytes ||
                projection.availability !=
                    forecast::MemoryCurrentProjectionAvailability::available) {
                numeric_failure = true;
                continue;
            }
            const auto predicted = static_cast<long double>(*projected_memory_bytes);
            const auto actual = static_cast<long double>(holdout->actual_memory_bytes);
            absolute_error += std::abs(predicted - actual);
            persistence_error +=
                std::abs(static_cast<long double>(origin.current_memory_bytes) - actual);
            signed_error += predicted - actual;
            relative_denominator += std::max(static_cast<long double>(origin.current_memory_bytes),
                                             kRelativeErrorDenominatorFloor);
            ++row.origin_count;
        }
        if (row.origin_count == 0U) {
            row.status = numeric_failure ? ForecastEvaluationStatus::numeric_result_unavailable
                         : horizon_is_aligned_with_nominal_interval(session_interval_ms_, horizon)
                             ? ForecastEvaluationStatus::holdout_observation_unavailable
                             : ForecastEvaluationStatus::horizon_not_aligned_with_nominal_interval;
        } else if (row.origin_count < 3U) {
            row.status = ForecastEvaluationStatus::insufficient_origins;
        } else {
            const auto count = static_cast<long double>(row.origin_count);
            row.mean_absolute_error_bytes = static_cast<double>(absolute_error / count);
            row.mean_persistence_absolute_error_bytes =
                static_cast<double>(persistence_error / count);
            row.mean_signed_error_bytes = static_cast<double>(signed_error / count);
            row.relative_mean_absolute_error =
                static_cast<double>(absolute_error / relative_denominator);
        }
        if (epoch.contains_incomplete_session) {
            apply_incomplete_session_exclusion(row);
        }
        rows_.push_back(std::move(row));
        current_session_row_indices_.push_back(rows_.size() - 1U);
    }
}

void ForecastEvaluationAnalyzer::close_epoch(
    Epoch &&epoch, const std::optional<ForecastEvaluationClosureReason> closure_reason) {
    if (completed_epoch_count_ >= kMaximumResultEpochs) {
        throw std::length_error(
            "The forecast evaluation epoch limit of 4096 was reached; split the manifest.");
    }
    const auto status = epoch.observation_count < kMinimumHistoryObservations
                            ? ForecastEvaluationStatus::insufficient_observations
                        : elapsed(epoch.range.first, epoch.range.latest) < kMinimumHistoryWindow
                            ? ForecastEvaluationStatus::insufficient_observation_window
                            : ForecastEvaluationStatus::evaluated;
    append_epoch_rows(epoch, status, closure_reason);
    ++completed_epoch_count_;
}

void ForecastEvaluationAnalyzer::close_unavailable_epoch(const ContainerIdentity &identity,
                                                         const UnavailableEpoch &epoch) {
    if (!epoch.pending_row_index) {
        return;
    }
    if (completed_epoch_count_ >= kMaximumResultEpochs) {
        throw std::length_error(
            "The forecast evaluation epoch limit of 4096 was reached; split the manifest.");
    }
    rows_.push_back({.identity = identity,
                     .epoch_index = *epoch.pending_row_index,
                     .horizon = std::nullopt,
                     .origin_count = 0U,
                     .status = ForecastEvaluationStatus::historical_current_memory_unavailable,
                     .underlying_status = std::nullopt,
                     .closure_reason = std::nullopt,
                     .mean_absolute_error_bytes = std::nullopt,
                     .mean_persistence_absolute_error_bytes = std::nullopt,
                     .mean_signed_error_bytes = std::nullopt,
                     .relative_mean_absolute_error = std::nullopt});
    current_session_row_indices_.push_back(rows_.size() - 1U);
    ++completed_epoch_count_;
}

std::expected<void, ForecastEvaluationAnalyzerError>
ForecastEvaluationAnalyzer::observe(const Observation &observation) {
    if (state_ != State::in_sample) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail = "An observation requires an open sample."});
    }
    if (observation.identity.container_id.empty() || observation.identity.cgroup_path.empty()) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_observation,
            .detail = "A container observation requires a non-empty identity."});
    }
    if (!sample_identities_.insert(observation.identity).second) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::duplicate_observation,
            .detail = "The container identity already has an observation in this sample."});
    }
    if (sample_identities_.size() > sampling::kSamplingMaximumContainersPerSample) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::resource_limit_exceeded,
            .detail = "The sample identity limit was reached."});
    }
    try {
        auto active = active_epochs_.find(observation.identity);
        if (!observation.current_memory_bytes) {
            if (unavailable_epochs_.contains(observation.identity)) {
                return {};
            }
            if (active != active_epochs_.end()) {
                close_epoch(std::move(active->second),
                            ForecastEvaluationClosureReason::historical_current_memory_unavailable);
                active_epochs_.erase(active);
                unavailable_epochs_.emplace(observation.identity,
                                            UnavailableEpoch{.pending_row_index = std::nullopt});
            } else {
                const auto [next, inserted] =
                    next_epoch_indices_.try_emplace(observation.identity, 1U);
                unavailable_epochs_.emplace(observation.identity,
                                            UnavailableEpoch{.pending_row_index = next->second++});
            }
            return {};
        }
        const std::uint64_t current_memory_bytes = *observation.current_memory_bytes;
        if (const auto unavailable = unavailable_epochs_.find(observation.identity);
            unavailable != unavailable_epochs_.end()) {
            close_unavailable_epoch(unavailable->first, unavailable->second);
            unavailable_epochs_.erase(unavailable);
        }
        if (active == active_epochs_.end()) {
            if (active_epochs_.size() >= kMaximumActiveEpochs) {
                return std::unexpected(ForecastEvaluationAnalyzerError{
                    .code = ForecastEvaluationAnalyzerErrorCode::resource_limit_exceeded,
                    .detail = "The active epoch limit of 1024 was reached."});
            }
            start_epoch(observation.identity, current_memory_bytes);
            active_epochs_.find(observation.identity)->second.observed_in_session = true;
            return {};
        }
        auto &epoch = active->second;
        epoch.observed_in_session = true;
        if (sample_time_ <= epoch.range.latest) {
            close_epoch(std::move(epoch),
                        ForecastEvaluationClosureReason::non_increasing_timestamps);
            active_epochs_.erase(active);
            start_epoch(observation.identity, current_memory_bytes);
            active_epochs_.find(observation.identity)->second.observed_in_session = true;
            return {};
        }
        update_holdouts(epoch, current_memory_bytes);
        append_observation(epoch, current_memory_bytes);
        retain_origin_if_eligible(epoch, current_memory_bytes);
        return {};
    } catch (const std::length_error &error) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::resource_limit_exceeded,
            .detail = error.what()});
    }
}

void ForecastEvaluationAnalyzer::close_absent_epochs() {
    std::vector<ContainerIdentity> absent;
    for (const auto &[identity, epoch] : active_epochs_) {
        (void)epoch;
        if (!sample_identities_.contains(identity))
            absent.push_back(identity);
    }
    for (const auto &identity : absent) {
        auto active = active_epochs_.find(identity);
        close_epoch(std::move(active->second),
                    ForecastEvaluationClosureReason::container_not_observed_continuously);
        active_epochs_.erase(active);
    }
    absent.clear();
    for (const auto &[identity, epoch] : unavailable_epochs_) {
        (void)epoch;
        if (!sample_identities_.contains(identity)) {
            absent.push_back(identity);
        }
    }
    for (const auto &identity : absent) {
        auto unavailable = unavailable_epochs_.find(identity);
        close_unavailable_epoch(unavailable->first, unavailable->second);
        unavailable_epochs_.erase(unavailable);
    }
}

std::expected<void, ForecastEvaluationAnalyzerError> ForecastEvaluationAnalyzer::end_sample() {
    if (state_ != State::in_sample) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail = "Ending a sample requires an open sample."});
    }
    try {
        close_absent_epochs();
        state_ = State::in_session;
        return {};
    } catch (const std::length_error &error) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::resource_limit_exceeded,
            .detail = error.what()});
    }
}

std::expected<void, ForecastEvaluationAnalyzerError>
ForecastEvaluationAnalyzer::end_session(const SessionEnd &session) {
    if (state_ != State::in_session) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail = "Ending a session requires an open session with no open sample."});
    }
    try {
        for (auto &[identity, epoch] : active_epochs_) {
            (void)identity;
            if (session.incomplete) {
                epoch.contains_incomplete_session = true;
            }
            close_epoch(std::move(epoch));
        }
        active_epochs_.clear();
        for (auto &[identity, epoch] : unavailable_epochs_) {
            close_unavailable_epoch(identity, epoch);
        }
        unavailable_epochs_.clear();
        if (session.incomplete) {
            for (const auto row_index : current_session_row_indices_) {
                auto &row = rows_[row_index];
                apply_incomplete_session_exclusion(row);
            }
        }
    } catch (const std::length_error &error) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::resource_limit_exceeded,
            .detail = error.what()});
    }
    state_ = State::between_sessions;
    return {};
}

std::expected<void, ForecastEvaluationAnalyzerError>
ForecastEvaluationAnalyzer::summarize(ForecastEvaluationReport &report) const {
    for (const auto &row : report.rows) {
        ++report.summary.status_counts[row.status];
        if (row.status == ForecastEvaluationStatus::evaluated)
            ++report.summary.evaluated_epoch_horizon_count;
    }
    report.summary.row_count = report.rows.size();
    for (const auto &horizon : horizons_) {
        long double model_mae{};
        long double persistence_mae{};
        long double bias{};
        long double relative_mae{};
        long double log_relative_mae{};
        std::uint64_t contributing_epochs{};
        std::uint64_t skill_epochs{};
        std::uint64_t persistence_exact_model_exact{};
        std::uint64_t persistence_exact_model_error{};
        for (const auto &row : report.rows) {
            if (row.horizon != horizon.duration) {
                continue;
            }
            const auto metrics = detail::evaluated_metrics(row);
            if (!metrics) {
                return std::unexpected(metrics.error());
            }
            if (!metrics->has_value()) {
                continue;
            }
            const detail::EvaluatedMetrics &evaluated = metrics->value();
            ++contributing_epochs;
            model_mae += evaluated.mean_absolute_error_bytes;
            persistence_mae += evaluated.mean_persistence_absolute_error_bytes;
            bias += evaluated.mean_signed_error_bytes;
            relative_mae += evaluated.relative_mean_absolute_error;
            if (evaluated.mean_persistence_absolute_error_bytes == 0.0) {
                if (evaluated.mean_absolute_error_bytes == 0.0) {
                    ++persistence_exact_model_exact;
                } else {
                    ++persistence_exact_model_error;
                }
                continue;
            }
            const auto ratio = std::max(
                static_cast<long double>(evaluated.mean_absolute_error_bytes) /
                    static_cast<long double>(evaluated.mean_persistence_absolute_error_bytes),
                kMinimumSkillRatio);
            log_relative_mae += std::log(ratio);
            ++skill_epochs;
        }
        ForecastEvaluationHorizonSummary summary{
            .horizon = horizon.duration,
            .contributing_epoch_count = contributing_epochs,
            .persistence_exact_model_exact_count = persistence_exact_model_exact,
            .persistence_exact_model_error_count = persistence_exact_model_error,
            .mean_epoch_absolute_error_bytes = std::nullopt,
            .mean_epoch_persistence_absolute_error_bytes = std::nullopt,
            .mean_epoch_signed_error_bytes = std::nullopt,
            .mean_epoch_relative_absolute_error = std::nullopt,
            .skill = std::nullopt};
        if (contributing_epochs != 0U) {
            const auto divisor = static_cast<long double>(contributing_epochs);
            summary.mean_epoch_absolute_error_bytes = static_cast<double>(model_mae / divisor);
            summary.mean_epoch_persistence_absolute_error_bytes =
                static_cast<double>(persistence_mae / divisor);
            summary.mean_epoch_signed_error_bytes = static_cast<double>(bias / divisor);
            summary.mean_epoch_relative_absolute_error =
                static_cast<double>(relative_mae / divisor);
        }
        if (skill_epochs != 0U) {
            summary.skill = static_cast<double>(
                1.0L - std::exp(log_relative_mae / static_cast<long double>(skill_epochs)));
        }
        report.summary.horizons.push_back(summary);
    }
    return {};
}

std::expected<ForecastEvaluationReport, ForecastEvaluationAnalyzerError>
ForecastEvaluationAnalyzer::finish() {
    if (state_ != State::between_sessions) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::invalid_event_sequence,
            .detail = "Finishing evaluation requires closed sessions and an unfinished analyzer."});
    }
    try {
        for (auto &[identity, epoch] : active_epochs_) {
            (void)identity;
            close_epoch(std::move(epoch));
        }
        active_epochs_.clear();
    } catch (const std::length_error &error) {
        return std::unexpected(ForecastEvaluationAnalyzerError{
            .code = ForecastEvaluationAnalyzerErrorCode::resource_limit_exceeded,
            .detail = error.what()});
    }
    ForecastEvaluationReport report{.summary = {}, .rows = std::move(rows_)};
    std::ranges::sort(report.rows, {}, [](const ForecastEvaluationRow &row) {
        return std::tuple{row.identity, row.epoch_index,
                          row.horizon.value_or(std::chrono::milliseconds::zero())};
    });
    const auto summary_result = summarize(report);
    if (!summary_result) {
        return std::unexpected(summary_result.error());
    }
    state_ = State::finished;
    return report;
}

} // namespace memoptima::forecast_evaluation

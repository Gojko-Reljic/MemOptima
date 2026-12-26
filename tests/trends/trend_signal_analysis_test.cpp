#include <memoptima/trends/trend_signal_analysis.hpp>

#include <memoptima/trends/trend_analysis_service.hpp>

#include "trends/trend_signal_input.hpp"
#include "trends/trend_signal_storage.hpp"
#include "trends/trend_transition.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <limits>
#include <type_traits>
#include <vector>

namespace memoptima::trends {
namespace {
using namespace std::chrono_literals;
using Metric = artifact::ArtifactMemoryMetric;
using Source = artifact::ArtifactMemorySource;
using detail::MissingSignal;
using detail::SignalReading;
using detail::TrendReplayAccess;

using LegacyService =
    std::expected<TrendAnalysis, TrendAnalysisError> (*)(const evidence::ArtifactManifest &);
using LegacyObserve =
    std::expected<void, TrendAnalyzerError> (TrendAnalyzer::*)(const TrendObservation &);
static_assert(std::is_same_v<decltype(&analyze_trend_manifest), LegacyService>);
static_assert(std::is_same_v<decltype(&TrendAnalyzer::observe), LegacyObserve>);
static_assert(std::is_aggregate_v<TrendAnalysis> && std::is_aggregate_v<TrendEpochResult> &&
              std::is_aggregate_v<TrendObservation>);
static_assert(std::is_aggregate_v<TrendSignalAnalysis> && std::is_aggregate_v<TrendSignalEpoch> &&
              std::is_aggregate_v<TrendSignalSession> && std::is_aggregate_v<TrendSignalWindow> &&
              std::is_aggregate_v<TrendPressureResult> && std::is_aggregate_v<TrendGaugeResult> &&
              std::is_aggregate_v<TrendCounterResult>);
static_assert(std::is_same_v<std::underlying_type_t<TrendSignalStatus>, std::uint8_t>);
static_assert(std::is_same_v<std::underlying_type_t<TrendSignalBreak>, std::uint8_t>);

TEST(TrendSignalCompatibility, PreservesLegacyAggregateBindingsAndResultOwnership) {
    TrendObservation observation{{"id", "/path"}, 0, {TrendMemoryMaximumKind::unlimited, 0}};
    const auto &[identity, current, maximum] = observation;
    EXPECT_EQ(current, 0U);
    EXPECT_EQ(maximum.kind, TrendMemoryMaximumKind::unlimited);
    TrendAnalysis original{};
    auto &[summary, epochs] = original;
    epochs.emplace_back().identity = identity;
    summary.epoch_count = epochs.size();
    TrendSignalAnalysis result{summary, {}, {}};
    result.epochs.emplace_back().epoch = epochs.front();
    epochs.clear();
    EXPECT_EQ(result.epochs.front().epoch.identity, identity);
    EXPECT_EQ(result.summary.epoch_count, 1U);
}

TEST(TrendSignalTest, PreservesDistinctMissingStatesAndAllNineValues) {
    evidence::ArtifactContainerObservation container{};
    const auto legacy = detail::project_trend_signals(1, container);
    ASSERT_TRUE(legacy);
    const auto &[anon, file, shmem, swap, some, full, refault_anon, refault_file, major] = *legacy;
    for (const auto &reading :
         {anon, file, shmem, swap, some, full, refault_anon, refault_file, major}) {
        EXPECT_EQ(reading, SignalReading{MissingSignal::absent_in_v1});
    }
    auto &memory = container.schema_v2_memory.emplace();
    auto signal = [&](Metric metric) -> auto & {
        return memory.signals.at(static_cast<std::size_t>(metric));
    };
    signal(Metric::stat_anonymous_bytes) = std::uint64_t{0};
    signal(Metric::stat_file_backed_bytes) = std::uint64_t{2};
    signal(Metric::stat_shmem_bytes) = std::uint64_t{3};
    signal(Metric::swap_current_bytes) = std::uint64_t{4};
    signal(Metric::psi_some) = evidence::ArtifactPsiMeasurement{1, 2, 3, 5};
    signal(Metric::psi_full) = evidence::ArtifactPsiMeasurement{4, 5, 6, 7};
    signal(Metric::stat_workingset_refault_anon) = std::uint64_t{8};
    signal(Metric::stat_workingset_refault_file) = std::uint64_t{9};
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    signal(Metric::stat_pgmajfault) = max;
    const auto values = detail::project_trend_signals(2, container);
    ASSERT_TRUE(values);
    EXPECT_EQ(values->anonymous, SignalReading{std::uint64_t{0}});
    EXPECT_EQ(values->file_backed, SignalReading{std::uint64_t{2}});
    EXPECT_EQ(values->shmem, SignalReading{std::uint64_t{3}});
    EXPECT_EQ(values->swap, SignalReading{std::uint64_t{4}});
    EXPECT_EQ(values->psi_some_us, SignalReading{std::uint64_t{5}});
    EXPECT_EQ(values->psi_full_us, SignalReading{std::uint64_t{7}});
    EXPECT_EQ(values->refault_anon, SignalReading{std::uint64_t{8}});
    EXPECT_EQ(values->refault_file, SignalReading{std::uint64_t{9}});
    EXPECT_EQ(values->major_faults, SignalReading{max});
    signal(Metric::psi_full) = evidence::ArtifactMemoryMetricNotExposed{Metric::psi_full};
    signal(Metric::swap_current_bytes) =
        evidence::ArtifactMemoryMetricUnavailable{Source::memory_swap_current};
    const auto partial = detail::project_trend_signals(2, container);
    ASSERT_TRUE(partial);
    EXPECT_EQ(partial->psi_full_us, SignalReading{MissingSignal::not_exposed});
    EXPECT_EQ(partial->swap, SignalReading{MissingSignal::unavailable});
    EXPECT_EQ(partial->psi_some_us, values->psi_some_us);
}

TEST(TrendSignalTest, RejectsInconsistentPayloadsAndTypedValues) {
    evidence::ArtifactContainerObservation container{};
    EXPECT_FALSE(detail::project_trend_signals(2, container));
    EXPECT_FALSE(detail::project_trend_signals(3, container));
    auto &memory = container.schema_v2_memory.emplace();
    EXPECT_FALSE(detail::project_trend_signals(1, container));
    // Default numeric values are invalid for PSI.
    EXPECT_FALSE(detail::project_trend_signals(2, container));
    memory.signals.at(static_cast<std::size_t>(Metric::psi_some)) =
        evidence::ArtifactPsiMeasurement{};
    memory.signals.at(static_cast<std::size_t>(Metric::psi_full)) =
        evidence::ArtifactPsiMeasurement{};
    ASSERT_TRUE(detail::project_trend_signals(2, container));
    auto &anon = memory.signals.at(static_cast<std::size_t>(Metric::stat_anonymous_bytes));
    anon = evidence::ArtifactPsiMeasurement{};
    EXPECT_FALSE(detail::project_trend_signals(2, container));
    anon = evidence::ArtifactMemoryMetricNotExposed{Metric::stat_shmem_bytes};
    EXPECT_FALSE(detail::project_trend_signals(2, container));
    anon = evidence::ArtifactMemoryMetricUnavailable{Source::memory_pressure};
    EXPECT_FALSE(detail::project_trend_signals(2, container));
}

class ProjectionSink final : public evidence::ArtifactSink {
  public:
    bool accepts_schema_v2() const noexcept override { return true; }
    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionStart &start) override {
        schema_ = start.schema_version;
        return {};
    }
    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSample &sample) override {
        for (const auto &container : sample.containers) {
            const auto input = detail::project_trend_signals(schema_, container);
            if (!input) {
                return std::unexpected(input.error());
            }
            readings.push_back(*input);
        }
        return {};
    }
    std::expected<void, evidence::ArtifactTraversalError>
    consume(const evidence::ArtifactSessionEnd &) override {
        return {};
    }

    std::vector<detail::TrendSignalInput> readings;

  private:
    std::uint32_t schema_{};
};

TEST(TrendSignalReplay, OwnsProjectedReadingsAfterTypedTraversal) {
    ProjectionSink sink;
    const auto traversal = evidence::traverse_artifact(MEMOPTIMA_V2_FIXTURE, sink);
    ASSERT_TRUE(traversal);
    ASSERT_EQ(sink.readings.size(), 2U);
    EXPECT_EQ(sink.readings.front().psi_full_us, SignalReading{std::uint64_t{43}});
    EXPECT_EQ(sink.readings.back().psi_full_us, SignalReading{MissingSignal::not_exposed});
    for (const auto &reading : sink.readings) {
        EXPECT_EQ(reading.psi_some_us, SignalReading{std::uint64_t{39}});
        EXPECT_EQ(reading.anonymous, SignalReading{std::uint64_t{19}});
        EXPECT_EQ(reading.swap, SignalReading{std::uint64_t{29}});
    }
}

TEST(TrendSignalTest, RejectsPrematureFinishBeforePreparingResultsAndPreservesEpochs) {
    TrendAnalyzer analyzer;
    ASSERT_TRUE(analyzer.begin_session({TrendTimePoint{}, 5000}));
    ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{}}));
    ASSERT_TRUE(analyzer.observe({{"id", "/a"}, 10, {TrendMemoryMaximumKind::unlimited, 0}}));

    const auto reject = [&] {
        const auto premature = TrendReplayAccess::finish_in_order(
            analyzer,
            [](std::size_t) {
                ADD_FAILURE() << "Invalid finish must not prepare result storage";
                return false;
            },
            [](TrendEpochResult &&) { ADD_FAILURE() << "Invalid finish emitted a row"; });
        ASSERT_FALSE(premature);
        EXPECT_EQ(premature.error().code, TrendAnalyzerErrorCode::invalid_event_sequence);
        const auto result = analyzer.finish();
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().code, TrendAnalyzerErrorCode::invalid_event_sequence);
    };
    reject();
    ASSERT_TRUE(analyzer.end_sample());
    reject();
    ASSERT_TRUE(analyzer.end_session({false}));
    const auto result = analyzer.finish();
    ASSERT_TRUE(result);
    ASSERT_EQ(result->epochs.size(), 1U);
    EXPECT_EQ(result->epochs.front().current_memory.last_bytes, 10U);
}

TEST(TrendSignalTest, KeepsInsertionSlotsAcrossIdentityReorderingAndAbsence) {
    TrendAnalyzer analyzer;
    ASSERT_TRUE(analyzer.begin_session({TrendTimePoint{}, 5000}));
    const TrendObservation first{{"id", "/z"}, 10, {TrendMemoryMaximumKind::unlimited, 0}};
    const TrendObservation second{{"id", "/a"}, 20, {TrendMemoryMaximumKind::unlimited, 0}};
    ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{}}));
    ASSERT_TRUE(analyzer.observe(first));
    ASSERT_TRUE(analyzer.observe(second));
    ASSERT_TRUE(analyzer.end_sample());
    ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{} + 5s}));
    ASSERT_TRUE(analyzer.end_sample());
    ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{} + 10s}));
    const auto a = TrendReplayAccess::observe(analyzer, second);
    const auto z = TrendReplayAccess::observe(analyzer, first);
    ASSERT_TRUE(a);
    ASSERT_TRUE(z);
    EXPECT_EQ(a->receiving_slot, 1U);
    EXPECT_EQ(z->receiving_slot, 0U);
    EXPECT_FALSE(z->sparse_gap);
    ASSERT_TRUE(analyzer.end_sample());
    ASSERT_TRUE(analyzer.end_session({false}));
    const auto analysis = analyzer.finish();
    ASSERT_TRUE(analysis);
    ASSERT_EQ(analysis->epochs.size(), 2U);
    EXPECT_EQ(analysis->epochs.front().identity, second.identity);
}

TEST(TrendSignalTest, ReportsOnlyTheAdjacentSparseGapAndKeepsSlotAcrossSamples) {
    TrendAnalyzer analyzer;
    ASSERT_TRUE(analyzer.begin_session({TrendTimePoint{}, 5000}));
    const TrendObservation item{{"id", "/a"}, 10, {TrendMemoryMaximumKind::finite, 100}};
    for (auto offset : {0s, 10s, 21s, 26s}) {
        ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{} + offset}));
        const auto step = TrendReplayAccess::observe(analyzer, item);
        ASSERT_TRUE(step);
        EXPECT_EQ(step->receiving_slot, 0U);
        EXPECT_FALSE(step->closed_slot);
        EXPECT_EQ(step->starts_epoch, offset == 0s);
        EXPECT_EQ(step->sparse_gap, offset == 21s);
        ASSERT_TRUE(analyzer.end_sample());
    }
    ASSERT_TRUE(analyzer.end_session({false}));
    const auto result = analyzer.finish();
    ASSERT_TRUE(result);
    ASSERT_EQ(result->epochs.size(), 1U);
    EXPECT_EQ(result->epochs.front().quality, TrendEvidenceQuality::sparse);
    EXPECT_EQ(result->epochs.front().observation_count, 4U);
}

TEST(TrendSignalTest, ReportsReplacementsClosuresAndRejectedDuplicates) {
    TrendAnalyzer analyzer;
    TrendObservation item{{"id", "/a"}, 10, {TrendMemoryMaximumKind::finite, 100}};
    ASSERT_TRUE(analyzer.begin_session({TrendTimePoint{}, 5000}));
    ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{}}));
    ASSERT_TRUE(analyzer.observe(item));
    const auto duplicate = TrendReplayAccess::observe(analyzer, item);
    ASSERT_FALSE(duplicate);
    EXPECT_EQ(duplicate.error().code, TrendAnalyzerErrorCode::duplicate_observation);
    ASSERT_TRUE(analyzer.end_sample());
    item.maximum_memory.bytes = 200;
    for (std::size_t slot : {1U, 2U}) {
        // A maximum change, then a repeated timestamp, each replace the previous slot.
        ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{} + 5s}));
        const auto replaced = TrendReplayAccess::observe(analyzer, item);
        ASSERT_TRUE(replaced);
        EXPECT_EQ(replaced->closed_slot, slot - 1);
        EXPECT_EQ(replaced->receiving_slot, slot);
        EXPECT_TRUE(replaced->starts_epoch);
        EXPECT_FALSE(replaced->sparse_gap);
        ASSERT_TRUE(analyzer.end_sample());
    }
    item.current_memory_bytes.reset();
    for (auto offset : {10s, 15s}) {
        ASSERT_TRUE(analyzer.begin_sample({TrendTimePoint{} + offset}));
        const auto closed = TrendReplayAccess::observe(analyzer, item);
        ASSERT_TRUE(closed);
        if (offset == 10s) {
            EXPECT_EQ(closed->closed_slot, 2U);
        } else {
            EXPECT_FALSE(closed->closed_slot);
        }
        EXPECT_FALSE(closed->receiving_slot);
        EXPECT_FALSE(closed->starts_epoch);
        ASSERT_TRUE(analyzer.end_sample());
    }
    ASSERT_TRUE(analyzer.end_session({true}));
    const auto result = analyzer.finish();
    ASSERT_TRUE(result);
    ASSERT_EQ(result->epochs.size(), 3U);
    EXPECT_EQ(result->epochs.back().termination_reason,
              TrendContinuityBreakReason::current_memory_unavailable);
}
} // namespace
} // namespace memoptima::trends

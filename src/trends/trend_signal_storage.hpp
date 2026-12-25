#pragma once

#include "trends/trend_signal_input.hpp"
#include "trends/trend_transition.hpp"

#include <memoptima/evidence/artifact_manifest.hpp>
#include <memoptima/forecast/memory_current_forecast.hpp>

#include <cstddef>

namespace memoptima::trends::detail {

// Fixed layout for the opt-in path only. Never embed this in TrendAnalyzer::Epoch.
struct GaugeState {
    TrendSignalWindow window{};
    forecast::MemoryCurrentForecastAccumulator signal;
    forecast::MemoryCurrentForecastAccumulator matched_current;

    [[nodiscard]] TrendGaugeResult finish() const;
};

struct CounterState {
    TrendSignalWindow window{};
    std::uint64_t latest{};
    std::uint64_t previous{};

    [[nodiscard]] TrendCounterResult finish() const;
    [[nodiscard]] TrendPressureResult finish_pressure() const;
};

struct TrendSignalState {
    TrendSamplePosition endpoint{};
    GaugeState anonymous;
    GaugeState file_backed;
    GaugeState shmem;
    GaugeState swap;
    CounterState psi_some;
    CounterState psi_full;
    CounterState refault_anon;
    CounterState refault_file;
    CounterState major_faults;

    // Called on the receiving slot of an accepted transition only.
    void add_signals(const TrendTransition &transition, const TrendSamplePosition &position,
                     std::uint64_t current_bytes, const TrendSignalInput &input);
};

// ADR-090 counts the embedded legacy result once. These checks cover fixed payloads.
// Vector capacities and temporary allocations must also be charged during finalization.
inline constexpr std::size_t kSignalResultBytes =
    sizeof(TrendSignalEpoch) - sizeof(TrendEpochResult);
inline constexpr std::size_t kSignalSharedBudget = std::size_t{64} * 1024U;
inline constexpr std::size_t kSignalPayloadBudget =
    std::size_t{12} * 1024U * 1024U + kSignalSharedBudget;
static_assert(sizeof(TrendSignalState) <= 2048U);
static_assert(kSignalResultBytes <= 1024U);
static_assert(sizeof(TrendSignalAnalysis) +
                  evidence::kArtifactManifestMaximumArtifacts *
                      (sizeof(TrendSignalSession) + sizeof(std::size_t)) <=
              kSignalSharedBudget);
static_assert(kMaximumEpochResults * (sizeof(TrendSignalState) + kSignalResultBytes) +
                  kSignalSharedBudget <=
              kSignalPayloadBudget);

} // namespace memoptima::trends::detail

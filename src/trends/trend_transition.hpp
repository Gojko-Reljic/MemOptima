#pragma once

#include <memoptima/trends/trend_analyzer.hpp>

#include <utility>

namespace memoptima::trends::detail {

inline constexpr std::size_t kMaximumEpochResults = 4096U;

// Slots are insertion indices valid until finish(). A replacement can close and open
// distinct slots in one step. Sparse describes only the incoming gap.
struct TrendTransition {
    std::optional<std::size_t> closed_slot;
    std::optional<std::size_t> receiving_slot;
    bool starts_epoch{};
    bool sparse_gap{};
};

struct TrendReplayAccess {
    [[nodiscard]] static std::expected<TrendTransition, TrendAnalyzerError>
    observe(TrendAnalyzer &analyzer, const TrendObservation &observation) {
        TrendTransition transition{};
        auto result = analyzer.observe_with_transition(observation, &transition);
        if (!result) {
            return std::unexpected{std::move(result.error())};
        }
        return transition;
    }
};

} // namespace memoptima::trends::detail

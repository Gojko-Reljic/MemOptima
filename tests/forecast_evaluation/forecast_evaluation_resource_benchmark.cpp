#include <memoptima/forecast_evaluation/forecast_evaluation_analyzer.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <iostream>
#include <string>
#include <vector>

namespace memoptima::forecast_evaluation {
namespace {

constexpr std::size_t kContainerCount = 1024U;
constexpr std::size_t kSampleCount = 270U;

[[nodiscard]] Observation observation(std::size_t container_index, std::size_t sample_index) {
    return {
        .identity = {.container_id = std::format("{:064x}", container_index),
                     .cgroup_path = std::format("/docker/{}", container_index)},
        .current_memory_bytes = 1'048'576U + static_cast<std::uint64_t>(container_index) +
                                static_cast<std::uint64_t>(sample_index * sample_index),
    };
}

} // namespace

int run_resource_benchmark() {
    ForecastEvaluationAnalyzer analyzer{ForecastEvaluationAnalyzer::default_horizons()};
    if (!analyzer.begin_session({.requested_interval_ms = 1'000U}).has_value()) {
        std::cerr << "Unable to begin the benchmark session.\n";
        return 1;
    }

    for (std::size_t sample_index{}; sample_index < kSampleCount; ++sample_index) {
        const auto captured_at = ForecastEvaluationTimePoint{
            std::chrono::seconds{static_cast<std::int64_t>(sample_index)}};
        if (!analyzer.begin_sample({.captured_at = captured_at}).has_value()) {
            std::cerr << "Unable to begin a benchmark sample.\n";
            return 1;
        }
        for (std::size_t container_index{}; container_index < kContainerCount; ++container_index) {
            if (!analyzer.observe(observation(container_index, sample_index)).has_value()) {
                std::cerr << "Unable to add a benchmark observation.\n";
                return 1;
            }
        }
        if (!analyzer.end_sample().has_value()) {
            std::cerr << "Unable to end a benchmark sample.\n";
            return 1;
        }
    }
    if (!analyzer.end_session({.incomplete = false}).has_value()) {
        std::cerr << "Unable to end the benchmark session.\n";
        return 1;
    }

    const auto report = analyzer.finish();
    if (!report.has_value()) {
        std::cerr << "Unable to finish the benchmark analysis.\n";
        return 1;
    }

    std::cout << "containers=" << kContainerCount << '\n';
    std::cout << "samples=" << kSampleCount << '\n';
    std::cout << "horizons=" << report->summary.horizons.size() << '\n';
    std::cout << "rows=" << report->rows.size() << '\n';
    return 0;
}

} // namespace memoptima::forecast_evaluation

int main() {
    try {
        return memoptima::forecast_evaluation::run_resource_benchmark();
    } catch (const std::exception &error) {
        std::cerr << "Benchmark failed: " << error.what() << '\n';
        return 1;
    }
}

#include <memoptima/artifact/schema_v2_vocabulary.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace memoptima::artifact {
namespace {

TEST(SchemaV2Vocabulary, DefinesTheFifteenCanonicalSourceNamesInCollectionOrder) {
    constexpr std::array sources{
        ArtifactMemorySource::memory_current,   ArtifactMemorySource::memory_min,
        ArtifactMemorySource::memory_low,       ArtifactMemorySource::memory_high,
        ArtifactMemorySource::memory_max,       ArtifactMemorySource::memory_peak,
        ArtifactMemorySource::memory_events,    ArtifactMemorySource::memory_events_local,
        ArtifactMemorySource::memory_stat,      ArtifactMemorySource::memory_swap_current,
        ArtifactMemorySource::memory_swap_high, ArtifactMemorySource::memory_swap_max,
        ArtifactMemorySource::memory_swap_peak, ArtifactMemorySource::memory_swap_events,
        ArtifactMemorySource::memory_pressure,
    };
    constexpr std::array<std::string_view, sources.size()> names{
        "memory.current",   "memory.min",          "memory.low",       "memory.high",
        "memory.max",       "memory.peak",         "memory.events",    "memory.events.local",
        "memory.stat",      "memory.swap.current", "memory.swap.high", "memory.swap.max",
        "memory.swap.peak", "memory.swap.events",  "memory.pressure",
    };

    for (std::size_t index = 0; index < sources.size(); ++index) {
        EXPECT_EQ(artifact_memory_source_name(sources[index]), names[index]);
        EXPECT_EQ(artifact_memory_source_from_name(names[index]), sources[index]);
    }
    EXPECT_FALSE(artifact_memory_source_from_name("memory.unknown").has_value());
}

TEST(SchemaV2Vocabulary, DefinesTheThirtySevenCanonicalMetricNamesAndTheirSources) {
    struct Expectation {
        ArtifactMemoryMetric metric;
        std::string_view name;
        ArtifactMemorySource source;
    };
    constexpr std::array expectations{
        Expectation{ArtifactMemoryMetric::current_bytes, "memory.current_bytes",
                    ArtifactMemorySource::memory_current},
        Expectation{ArtifactMemoryMetric::min_bytes, "memory.min_bytes",
                    ArtifactMemorySource::memory_min},
        Expectation{ArtifactMemoryMetric::low_bytes, "memory.low_bytes",
                    ArtifactMemorySource::memory_low},
        Expectation{ArtifactMemoryMetric::high_bytes, "memory.high_bytes",
                    ArtifactMemorySource::memory_high},
        Expectation{ArtifactMemoryMetric::max_bytes, "memory.max_bytes",
                    ArtifactMemorySource::memory_max},
        Expectation{ArtifactMemoryMetric::peak_bytes, "memory.peak_bytes",
                    ArtifactMemorySource::memory_peak},
        Expectation{ArtifactMemoryMetric::events_low, "memory.events.low",
                    ArtifactMemorySource::memory_events},
        Expectation{ArtifactMemoryMetric::events_high, "memory.events.high",
                    ArtifactMemorySource::memory_events},
        Expectation{ArtifactMemoryMetric::events_max, "memory.events.max",
                    ArtifactMemorySource::memory_events},
        Expectation{ArtifactMemoryMetric::events_oom, "memory.events.oom",
                    ArtifactMemorySource::memory_events},
        Expectation{ArtifactMemoryMetric::events_oom_kill, "memory.events.oom_kill",
                    ArtifactMemorySource::memory_events},
        Expectation{ArtifactMemoryMetric::events_oom_group_kill, "memory.events.oom_group_kill",
                    ArtifactMemorySource::memory_events},
        Expectation{ArtifactMemoryMetric::events_local_low, "memory.events_local.low",
                    ArtifactMemorySource::memory_events_local},
        Expectation{ArtifactMemoryMetric::events_local_high, "memory.events_local.high",
                    ArtifactMemorySource::memory_events_local},
        Expectation{ArtifactMemoryMetric::events_local_max, "memory.events_local.max",
                    ArtifactMemorySource::memory_events_local},
        Expectation{ArtifactMemoryMetric::events_local_oom, "memory.events_local.oom",
                    ArtifactMemorySource::memory_events_local},
        Expectation{ArtifactMemoryMetric::events_local_oom_kill, "memory.events_local.oom_kill",
                    ArtifactMemorySource::memory_events_local},
        Expectation{ArtifactMemoryMetric::events_local_oom_group_kill,
                    "memory.events_local.oom_group_kill",
                    ArtifactMemorySource::memory_events_local},
        Expectation{ArtifactMemoryMetric::stat_anonymous_bytes, "memory.stat.anonymous_bytes",
                    ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_file_backed_bytes, "memory.stat.file_backed_bytes",
                    ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_inactive_file_bytes,
                    "memory.stat.inactive_file_bytes", ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_active_file_bytes, "memory.stat.active_file_bytes",
                    ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_shmem_bytes, "memory.stat.shmem_bytes",
                    ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_file_dirty_bytes, "memory.stat.file_dirty_bytes",
                    ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_file_writeback_bytes,
                    "memory.stat.file_writeback_bytes", ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_workingset_refault_anon,
                    "memory.stat.workingset_refault_anon", ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_workingset_refault_file,
                    "memory.stat.workingset_refault_file", ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::stat_pgmajfault, "memory.stat.pgmajfault",
                    ArtifactMemorySource::memory_stat},
        Expectation{ArtifactMemoryMetric::swap_current_bytes, "memory.swap.current_bytes",
                    ArtifactMemorySource::memory_swap_current},
        Expectation{ArtifactMemoryMetric::swap_high_bytes, "memory.swap.high_bytes",
                    ArtifactMemorySource::memory_swap_high},
        Expectation{ArtifactMemoryMetric::swap_max_bytes, "memory.swap.max_bytes",
                    ArtifactMemorySource::memory_swap_max},
        Expectation{ArtifactMemoryMetric::swap_peak_bytes, "memory.swap.peak_bytes",
                    ArtifactMemorySource::memory_swap_peak},
        Expectation{ArtifactMemoryMetric::swap_events_high, "memory.swap.events.high",
                    ArtifactMemorySource::memory_swap_events},
        Expectation{ArtifactMemoryMetric::swap_events_max, "memory.swap.events.max",
                    ArtifactMemorySource::memory_swap_events},
        Expectation{ArtifactMemoryMetric::swap_events_fail, "memory.swap.events.fail",
                    ArtifactMemorySource::memory_swap_events},
        Expectation{ArtifactMemoryMetric::psi_some, "memory.psi.some",
                    ArtifactMemorySource::memory_pressure},
        Expectation{ArtifactMemoryMetric::psi_full, "memory.psi.full",
                    ArtifactMemorySource::memory_pressure},
    };

    EXPECT_EQ(expectations.size(), 37U);
    for (const auto &expectation : expectations) {
        EXPECT_EQ(artifact_memory_metric_name(expectation.metric), expectation.name);
        EXPECT_EQ(artifact_memory_metric_from_name(expectation.name), expectation.metric);
        EXPECT_EQ(artifact_memory_metric_source(expectation.metric), expectation.source);
    }
    EXPECT_FALSE(artifact_memory_metric_from_name("memory.events.unknown").has_value());
    EXPECT_FALSE(
        artifact_memory_metric_source(std::bit_cast<ArtifactMemoryMetric>(std::uint8_t{37U}))
            .has_value());
}

TEST(SchemaV2Vocabulary, AcceptsUnlimitedOnlyForTheSixConfiguredLimitMetrics) {
    constexpr std::array unlimited_metrics{
        ArtifactMemoryMetric::min_bytes,       ArtifactMemoryMetric::low_bytes,
        ArtifactMemoryMetric::high_bytes,      ArtifactMemoryMetric::max_bytes,
        ArtifactMemoryMetric::swap_high_bytes, ArtifactMemoryMetric::swap_max_bytes,
    };

    for (const auto metric : unlimited_metrics)
        EXPECT_TRUE(artifact_memory_metric_accepts_unlimited(metric));
    EXPECT_FALSE(artifact_memory_metric_accepts_unlimited(ArtifactMemoryMetric::current_bytes));
    EXPECT_FALSE(artifact_memory_metric_accepts_unlimited(ArtifactMemoryMetric::peak_bytes));
    EXPECT_FALSE(artifact_memory_metric_accepts_unlimited(ArtifactMemoryMetric::psi_some));
}

TEST(SchemaV2Vocabulary, DefinesCanonicalUnavailableSourceDiagnostics) {
    struct Expectation {
        ArtifactUnavailableSourceCode code;
        std::string_view name;
        std::string_view detail;
    };
    constexpr std::array expectations{
        Expectation{ArtifactUnavailableSourceCode::not_found, "not_found",
                    "The source file was not found."},
        Expectation{ArtifactUnavailableSourceCode::permission_denied, "permission_denied",
                    "Permission was denied while reading the source file."},
        Expectation{ArtifactUnavailableSourceCode::read_failed, "read_failed",
                    "The source file could not be read."},
        Expectation{ArtifactUnavailableSourceCode::size_limit_exceeded, "size_limit_exceeded",
                    "The source file exceeds the configured size limit."},
        Expectation{ArtifactUnavailableSourceCode::invalid_syntax, "invalid_syntax",
                    "The source file has invalid syntax."},
        Expectation{ArtifactUnavailableSourceCode::duplicate_key, "duplicate_key",
                    "The source file contains a duplicate key."},
        Expectation{ArtifactUnavailableSourceCode::numeric_overflow, "numeric_overflow",
                    "A numeric value in the source file exceeds the supported range."},
    };

    for (const auto &expectation : expectations) {
        EXPECT_EQ(artifact_unavailable_source_code_name(expectation.code), expectation.name);
        EXPECT_EQ(artifact_unavailable_source_canonical_detail(expectation.code),
                  expectation.detail);
        EXPECT_LE(expectation.detail.size(), 256U);
        EXPECT_TRUE(
            std::all_of(expectation.detail.begin(), expectation.detail.end(), [](char value) {
                const auto byte = static_cast<unsigned char>(value);
                return byte >= 0x20U && byte <= 0x7EU;
            }));
        EXPECT_EQ(artifact_unavailable_source_code_from_name(expectation.name), expectation.code);
    }
}

} // namespace
} // namespace memoptima::artifact

#include "sampling/schema_v2_model.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>

namespace memoptima::sampling::detail {
namespace {

template <typename Enum> [[nodiscard]] constexpr std::size_t index(const Enum value) {
    return static_cast<std::size_t>(value);
}

[[nodiscard]] linux::CgroupMemoryV2Collection valid_collection() {
    linux::CgroupMemoryV2Collection collection{};
    collection.sources.fill(linux::CgroupMemoryV2SourceAvailable{});
    for (std::size_t metric_index{}; metric_index < linux::kCgroupMemoryV2MetricCount;
         ++metric_index) {
        const auto metric = static_cast<linux::CgroupMemoryV2Metric>(metric_index);
        if (linux::cgroup_memory_v2_metric_accepts_unlimited(metric)) {
            collection.metrics[metric_index] = linux::CgroupMemoryV2MemoryLimit{
                .kind = linux::CgroupMemoryV2MemoryLimitKind::finite, .bytes = 1U};
        } else if (metric == linux::CgroupMemoryV2Metric::psi_some ||
                   metric == linux::CgroupMemoryV2Metric::psi_full) {
            collection.metrics[metric_index] =
                linux::CgroupMemoryV2PsiMeasurement{.average_10_centipercent = 1U,
                                                    .average_60_centipercent = 2U,
                                                    .average_300_centipercent = 3U,
                                                    .total_microseconds = 4U};
        } else {
            collection.metrics[metric_index] = std::uint64_t{1U};
        }
    }
    return collection;
}

TEST(SchemaV2MemoryModel, MapsSourcesCodesAndMetricsBijectively) {
    static_assert(static_cast<std::size_t>(artifact::ArtifactMemorySource::memory_pressure) + 1U ==
                  linux::kCgroupMemoryV2SourceCount);
    static_assert(
        static_cast<std::size_t>(artifact::ArtifactUnavailableSourceCode::numeric_overflow) + 1U ==
        7U);
    static_assert(static_cast<std::size_t>(artifact::ArtifactMemoryMetric::psi_full) + 1U ==
                  linux::kCgroupMemoryV2MetricCount);
    constexpr std::array linux_sources{
        linux::CgroupMemoryV2Source::memory_current,
        linux::CgroupMemoryV2Source::memory_min,
        linux::CgroupMemoryV2Source::memory_low,
        linux::CgroupMemoryV2Source::memory_high,
        linux::CgroupMemoryV2Source::memory_max,
        linux::CgroupMemoryV2Source::memory_peak,
        linux::CgroupMemoryV2Source::memory_events,
        linux::CgroupMemoryV2Source::memory_events_local,
        linux::CgroupMemoryV2Source::memory_stat,
        linux::CgroupMemoryV2Source::memory_swap_current,
        linux::CgroupMemoryV2Source::memory_swap_high,
        linux::CgroupMemoryV2Source::memory_swap_max,
        linux::CgroupMemoryV2Source::memory_swap_peak,
        linux::CgroupMemoryV2Source::memory_swap_events,
        linux::CgroupMemoryV2Source::memory_pressure,
    };
    constexpr std::array artifact_sources{
        artifact::ArtifactMemorySource::memory_current,
        artifact::ArtifactMemorySource::memory_min,
        artifact::ArtifactMemorySource::memory_low,
        artifact::ArtifactMemorySource::memory_high,
        artifact::ArtifactMemorySource::memory_max,
        artifact::ArtifactMemorySource::memory_peak,
        artifact::ArtifactMemorySource::memory_events,
        artifact::ArtifactMemorySource::memory_events_local,
        artifact::ArtifactMemorySource::memory_stat,
        artifact::ArtifactMemorySource::memory_swap_current,
        artifact::ArtifactMemorySource::memory_swap_high,
        artifact::ArtifactMemorySource::memory_swap_max,
        artifact::ArtifactMemorySource::memory_swap_peak,
        artifact::ArtifactMemorySource::memory_swap_events,
        artifact::ArtifactMemorySource::memory_pressure,
    };
    constexpr std::array linux_codes{
        linux::CgroupMemoryV2UnavailableSourceCode::not_found,
        linux::CgroupMemoryV2UnavailableSourceCode::permission_denied,
        linux::CgroupMemoryV2UnavailableSourceCode::read_failed,
        linux::CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded,
        linux::CgroupMemoryV2UnavailableSourceCode::invalid_syntax,
        linux::CgroupMemoryV2UnavailableSourceCode::duplicate_key,
        linux::CgroupMemoryV2UnavailableSourceCode::numeric_overflow,
    };
    constexpr std::array artifact_codes{
        artifact::ArtifactUnavailableSourceCode::not_found,
        artifact::ArtifactUnavailableSourceCode::permission_denied,
        artifact::ArtifactUnavailableSourceCode::read_failed,
        artifact::ArtifactUnavailableSourceCode::size_limit_exceeded,
        artifact::ArtifactUnavailableSourceCode::invalid_syntax,
        artifact::ArtifactUnavailableSourceCode::duplicate_key,
        artifact::ArtifactUnavailableSourceCode::numeric_overflow,
    };

    static_assert(linux_sources.size() == linux::kCgroupMemoryV2SourceCount);
    static_assert(linux_codes.size() == 7U);
    for (std::size_t item{}; item < linux_sources.size(); ++item) {
        EXPECT_EQ(map_cgroup_memory_v2_source(linux_sources[item]), artifact_sources[item]);
        EXPECT_EQ(map_artifact_memory_source(artifact_sources[item]), linux_sources[item]);
        EXPECT_EQ(linux::cgroup_memory_v2_source_name(linux_sources[item]),
                  artifact::artifact_memory_source_name(artifact_sources[item]));
    }
    for (std::size_t item{}; item < linux_codes.size(); ++item) {
        EXPECT_EQ(map_cgroup_memory_v2_unavailable_source_code(linux_codes[item]),
                  artifact_codes[item]);
        EXPECT_EQ(map_artifact_unavailable_source_code(artifact_codes[item]), linux_codes[item]);
        EXPECT_EQ(linux::cgroup_memory_v2_unavailable_source_code_name(linux_codes[item]),
                  artifact::artifact_unavailable_source_code_name(artifact_codes[item]));
        EXPECT_FALSE(
            artifact::artifact_unavailable_source_canonical_detail(artifact_codes[item]).empty());
    }

    for (std::size_t item{}; item < linux::kCgroupMemoryV2MetricCount; ++item) {
        const auto linux_metric = static_cast<linux::CgroupMemoryV2Metric>(item);
        const auto artifact_metric = map_cgroup_memory_v2_metric(linux_metric);
        ASSERT_TRUE(artifact_metric.has_value());
        EXPECT_EQ(map_artifact_memory_metric(*artifact_metric), linux_metric);
        ASSERT_TRUE(artifact::artifact_memory_metric_source(*artifact_metric).has_value());
        EXPECT_EQ(map_cgroup_memory_v2_source(linux::cgroup_memory_v2_metric_source(linux_metric)),
                  artifact::artifact_memory_metric_source(*artifact_metric));
        EXPECT_EQ(linux::cgroup_memory_v2_metric_accepts_unlimited(linux_metric),
                  artifact::artifact_memory_metric_accepts_unlimited(*artifact_metric));
    }
}

TEST(SchemaV2MemoryModel, DerivesCanonicalDiagnosticListsFromCollectionState) {
    auto collection = valid_collection();
    collection.sources[index(linux::CgroupMemoryV2Source::memory_min)] =
        linux::CgroupMemoryV2SourceNotExposed{};
    collection.metrics[index(linux::CgroupMemoryV2Metric::min_bytes)].reset();
    collection.metrics[index(linux::CgroupMemoryV2Metric::events_oom_group_kill)].reset();
    collection.sources[index(linux::CgroupMemoryV2Source::memory_events_local)] =
        linux::CgroupMemoryV2SourceNotExposed{};
    collection.sources[index(linux::CgroupMemoryV2Source::memory_stat)] =
        linux::CgroupMemoryV2SourceUnavailable{
            .code = linux::CgroupMemoryV2UnavailableSourceCode::invalid_syntax};
    for (std::size_t metric_index{}; metric_index < linux::kCgroupMemoryV2MetricCount;
         ++metric_index) {
        const auto metric = static_cast<linux::CgroupMemoryV2Metric>(metric_index);
        if (linux::cgroup_memory_v2_metric_source(metric) ==
            linux::CgroupMemoryV2Source::memory_stat)
            collection.metrics[metric_index].reset();
        if (linux::cgroup_memory_v2_metric_source(metric) ==
            linux::CgroupMemoryV2Source::memory_events_local)
            collection.metrics[metric_index].reset();
    }

    const auto model = map_cgroup_memory_v2_collection(collection);

    ASSERT_TRUE(model.has_value());
    EXPECT_EQ(model->unavailable_sources.size(), 1U);
    EXPECT_EQ(model->unavailable_sources.front().source,
              artifact::ArtifactMemorySource::memory_stat);
    EXPECT_EQ(model->unavailable_sources.front().code,
              artifact::ArtifactUnavailableSourceCode::invalid_syntax);
    EXPECT_TRUE(evidence::artifact_unavailable_source_has_canonical_detail(
        model->unavailable_sources.front()));
    const std::array expected_not_exposed{
        artifact::ArtifactMemoryMetric::min_bytes,
        artifact::ArtifactMemoryMetric::events_oom_group_kill,
        artifact::ArtifactMemoryMetric::events_local_low,
        artifact::ArtifactMemoryMetric::events_local_high,
        artifact::ArtifactMemoryMetric::events_local_max,
        artifact::ArtifactMemoryMetric::events_local_oom,
        artifact::ArtifactMemoryMetric::events_local_oom_kill,
        artifact::ArtifactMemoryMetric::events_local_oom_group_kill,
    };
    ASSERT_EQ(model->not_exposed_metrics.size(), expected_not_exposed.size());
    for (std::size_t item{}; item < expected_not_exposed.size(); ++item)
        EXPECT_EQ(model->not_exposed_metrics[item], expected_not_exposed[item]);

    for (std::size_t metric_index{}; metric_index < linux::kCgroupMemoryV2MetricCount;
         ++metric_index) {
        const auto linux_metric = static_cast<linux::CgroupMemoryV2Metric>(metric_index);
        if (linux::cgroup_memory_v2_metric_source(linux_metric) !=
            linux::CgroupMemoryV2Source::memory_stat)
            continue;
        const auto artifact_metric = map_cgroup_memory_v2_metric(linux_metric);
        ASSERT_TRUE(artifact_metric.has_value());
        const auto *unavailable = std::get_if<evidence::ArtifactMemoryMetricUnavailable>(
            &model->signals[index(*artifact_metric)]);
        ASSERT_NE(unavailable, nullptr);
        EXPECT_EQ(unavailable->source, artifact::ArtifactMemorySource::memory_stat);
    }
}

TEST(SchemaV2MemoryModel, RejectsValuesFromUnavailableOrNotExposedSources) {
    auto collection = valid_collection();
    collection.sources[index(linux::CgroupMemoryV2Source::memory_current)] =
        linux::CgroupMemoryV2SourceUnavailable{
            .code = linux::CgroupMemoryV2UnavailableSourceCode::read_failed};

    EXPECT_EQ(map_cgroup_memory_v2_collection(collection).error(),
              SchemaV2MemoryModelError::invalid_linux_collection);

    collection = valid_collection();
    collection.sources[index(linux::CgroupMemoryV2Source::memory_low)] =
        linux::CgroupMemoryV2SourceNotExposed{};
    EXPECT_EQ(map_cgroup_memory_v2_collection(collection).error(),
              SchemaV2MemoryModelError::invalid_linux_collection);
}

TEST(SchemaV2MemoryModel, RejectsWrongValueTypesUnlimitedAndOutOfRangePsi) {
    auto collection = valid_collection();
    collection.metrics[index(linux::CgroupMemoryV2Metric::stat_shmem_bytes)] =
        linux::CgroupMemoryV2PsiMeasurement{};
    EXPECT_EQ(map_cgroup_memory_v2_collection(collection).error(),
              SchemaV2MemoryModelError::invalid_linux_collection);

    collection = valid_collection();
    collection.metrics[index(linux::CgroupMemoryV2Metric::peak_bytes)] =
        linux::CgroupMemoryV2MemoryLimit{.kind = linux::CgroupMemoryV2MemoryLimitKind::unlimited};
    EXPECT_EQ(map_cgroup_memory_v2_collection(collection).error(),
              SchemaV2MemoryModelError::invalid_linux_collection);

    collection = valid_collection();
    collection.metrics[index(linux::CgroupMemoryV2Metric::psi_some)] =
        linux::CgroupMemoryV2PsiMeasurement{.average_10_centipercent = 10'001U,
                                            .average_60_centipercent = 0U,
                                            .average_300_centipercent = 0U,
                                            .total_microseconds = 0U};
    EXPECT_EQ(map_cgroup_memory_v2_collection(collection).error(),
              SchemaV2MemoryModelError::invalid_linux_collection);
}

TEST(SchemaV2SampleModel, StartsWithSeparateZeroEntryCounters) {
    const SchemaV2SampleModel sample{};

    EXPECT_EQ(sample.invalid_container_id_entry_count, 0U);
    EXPECT_EQ(sample.container_limit_omitted_entry_count, 0U);
}

} // namespace
} // namespace memoptima::sampling::detail

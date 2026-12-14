#include <memoptima/evidence/schema_v2.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <variant>

namespace memoptima::evidence {
namespace {

TEST(EvidenceSchemaV2, RequiresCanonicalUnavailableSourceDiagnosticDetails) {
    const ArtifactUnavailableSourceDiagnostic canonical{
        .source = artifact::ArtifactMemorySource::memory_stat,
        .code = artifact::ArtifactUnavailableSourceCode::invalid_syntax,
        .detail = "The source file has invalid syntax.",
    };

    EXPECT_TRUE(artifact_unavailable_source_has_canonical_detail(canonical));

    const ArtifactUnavailableSourceDiagnostic noncanonical{
        .source = artifact::ArtifactMemorySource::memory_stat,
        .code = artifact::ArtifactUnavailableSourceCode::invalid_syntax,
        .detail = "The source file has malformed syntax.",
    };
    EXPECT_FALSE(artifact_unavailable_source_has_canonical_detail(noncanonical));

    const ArtifactUnavailableSourceDiagnostic unknown{
        .source = artifact::ArtifactMemorySource::memory_stat,
        .code = std::bit_cast<artifact::ArtifactUnavailableSourceCode>(std::uint8_t{7U}),
        .detail = {},
    };
    EXPECT_FALSE(artifact_unavailable_source_has_canonical_detail(unknown));
}

TEST(EvidenceSchemaV2, RepresentsTheThreeSignalStatesWithoutAnOptionalNullConvention) {
    ArtifactMemorySignal<std::uint64_t> value{42U};
    ArtifactMemorySignal<std::uint64_t> not_exposed{
        ArtifactMemoryMetricNotExposed{.metric = artifact::ArtifactMemoryMetric::psi_full}};
    ArtifactMemorySignal<std::uint64_t> unavailable{
        ArtifactMemoryMetricUnavailable{.source = artifact::ArtifactMemorySource::memory_pressure}};

    EXPECT_TRUE(std::holds_alternative<std::uint64_t>(value));
    EXPECT_EQ(std::get<std::uint64_t>(value), 42U);
    EXPECT_TRUE(std::holds_alternative<ArtifactMemoryMetricNotExposed>(not_exposed));
    EXPECT_EQ(std::get<ArtifactMemoryMetricNotExposed>(not_exposed).metric,
              artifact::ArtifactMemoryMetric::psi_full);
    EXPECT_TRUE(std::holds_alternative<ArtifactMemoryMetricUnavailable>(unavailable));
    EXPECT_EQ(std::get<ArtifactMemoryMetricUnavailable>(unavailable).source,
              artifact::ArtifactMemorySource::memory_pressure);
}

TEST(EvidenceSchemaV2, UsesIntegralPsiMeasurements) {
    const ArtifactPsiMeasurement measurement{.average_10_centipercent = 1234U,
                                             .average_60_centipercent = 0U,
                                             .average_300_centipercent = 10'000U,
                                             .total_microseconds = 9U};

    EXPECT_EQ(measurement.average_10_centipercent, 1234U);
    EXPECT_EQ(measurement.average_300_centipercent, 10'000U);
    EXPECT_EQ(measurement.total_microseconds, 9U);
}

} // namespace
} // namespace memoptima::evidence

#pragma once

#include <memoptima/artifact/schema_v2_vocabulary.hpp>

#include <cstdint>
#include <string>
#include <variant>

namespace memoptima::evidence {

struct ArtifactUnavailableSourceDiagnostic {
    artifact::ArtifactMemorySource source;
    artifact::ArtifactUnavailableSourceCode code;
    std::string detail;
};

struct ArtifactMemoryMetricNotExposed {
    artifact::ArtifactMemoryMetric metric;
};

struct ArtifactMemoryMetricUnavailable {
    artifact::ArtifactMemorySource source;
};

// A schema-v2 signal is either observed, known not to be exposed, or unavailable from one source.
template <typename Value>
using ArtifactMemorySignal =
    std::variant<Value, ArtifactMemoryMetricNotExposed, ArtifactMemoryMetricUnavailable>;

struct ArtifactPsiMeasurement {
    std::uint16_t average_10_centipercent;
    std::uint16_t average_60_centipercent;
    std::uint16_t average_300_centipercent;
    std::uint64_t total_microseconds;
};

[[nodiscard]] bool artifact_unavailable_source_has_canonical_detail(
    const ArtifactUnavailableSourceDiagnostic &diagnostic);

} // namespace memoptima::evidence

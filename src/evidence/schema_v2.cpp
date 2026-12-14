#include <memoptima/evidence/schema_v2.hpp>

namespace memoptima::evidence {

bool artifact_unavailable_source_has_canonical_detail(
    const ArtifactUnavailableSourceDiagnostic &diagnostic) {
    const std::string_view canonical_detail =
        artifact::artifact_unavailable_source_canonical_detail(diagnostic.code);
    return !canonical_detail.empty() && diagnostic.detail == canonical_detail;
}

} // namespace memoptima::evidence

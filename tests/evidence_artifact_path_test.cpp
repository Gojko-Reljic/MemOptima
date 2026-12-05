#include "evidence_artifact_path.hpp"

#include <gtest/gtest.h>

namespace memoptima::evidence::detail {
namespace {

[[nodiscard]] std::filesystem::path manifest_directory() { return "/m"; }

TEST(EvidenceArtifactPath, AcceptsArtifactDirectlyBeneathManifestDirectory) {
    const auto relative = relative_artifact_path(manifest_directory(), "/m/a.jsonl");

    ASSERT_TRUE(relative.has_value());
    EXPECT_EQ(*relative, "a.jsonl");
}

TEST(EvidenceArtifactPath, AcceptsArtifactInManifestSubdirectory) {
    const auto relative = relative_artifact_path(manifest_directory(), "/m/sub/a.jsonl");

    ASSERT_TRUE(relative.has_value());
    EXPECT_EQ(*relative, "sub/a.jsonl");
}

TEST(EvidenceArtifactPath, RejectsArtifactOutsideManifestDirectory) {
    EXPECT_FALSE(relative_artifact_path(manifest_directory(), "/other/a.jsonl").has_value());
}

TEST(EvidenceArtifactPath, RejectsArtifactThatLexicallyEscapesManifestDirectory) {
    EXPECT_FALSE(relative_artifact_path(manifest_directory(), "/m/../x.jsonl").has_value());
}

TEST(EvidenceArtifactPath, RejectsManifestDirectoryItself) {
    EXPECT_FALSE(relative_artifact_path(manifest_directory(), manifest_directory()).has_value());
}

TEST(EvidenceArtifactPath, RejectsEmptyArtifactPath) {
    EXPECT_FALSE(relative_artifact_path(manifest_directory(), {}).has_value());
}

} // namespace
} // namespace memoptima::evidence::detail

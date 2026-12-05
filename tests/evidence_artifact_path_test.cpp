#include "evidence_artifact_path.hpp"

#include <gtest/gtest.h>

namespace memoptima::evidence::detail {
namespace {

const std::filesystem::path kManifestDirectory{"/m"};

TEST(EvidenceArtifactPath, AcceptsArtifactDirectlyBeneathManifestDirectory) {
    const auto relative = relative_artifact_path(kManifestDirectory, "/m/a.jsonl");

    ASSERT_TRUE(relative.has_value());
    EXPECT_EQ(*relative, "a.jsonl");
}

TEST(EvidenceArtifactPath, AcceptsArtifactInManifestSubdirectory) {
    const auto relative = relative_artifact_path(kManifestDirectory, "/m/sub/a.jsonl");

    ASSERT_TRUE(relative.has_value());
    EXPECT_EQ(*relative, "sub/a.jsonl");
}

TEST(EvidenceArtifactPath, RejectsArtifactOutsideManifestDirectory) {
    EXPECT_FALSE(relative_artifact_path(kManifestDirectory, "/other/a.jsonl").has_value());
}

TEST(EvidenceArtifactPath, RejectsArtifactThatLexicallyEscapesManifestDirectory) {
    EXPECT_FALSE(relative_artifact_path(kManifestDirectory, "/m/../x.jsonl").has_value());
}

TEST(EvidenceArtifactPath, RejectsManifestDirectoryItself) {
    EXPECT_FALSE(relative_artifact_path(kManifestDirectory, kManifestDirectory).has_value());
}

TEST(EvidenceArtifactPath, RejectsEmptyArtifactPath) {
    EXPECT_FALSE(relative_artifact_path(kManifestDirectory, {}).has_value());
}

} // namespace
} // namespace memoptima::evidence::detail

#pragma once

#include <filesystem>
#include <optional>

namespace memoptima::evidence::detail {

// Converts an artifact path to the descriptor-relative form required by the evidence reader.
// Rejects paths outside the manifest directory and the directory itself.
[[nodiscard]] inline std::optional<std::filesystem::path>
relative_artifact_path(const std::filesystem::path &manifest_directory,
                       const std::filesystem::path &artifact_path) {
    auto relative = artifact_path.lexically_relative(manifest_directory);
    if (relative.empty() || relative == "." || relative.is_absolute() ||
        *relative.begin() == "..") {
        return std::nullopt;
    }
    return relative;
}

} // namespace memoptima::evidence::detail

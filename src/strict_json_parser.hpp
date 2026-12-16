#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include <nlohmann/json.hpp>

namespace memoptima::detail {

inline constexpr std::size_t kStrictJsonMaximumNestingDepth = 64U;

struct StrictJsonDuplicateKey {
    std::string object_path;
    std::string key;
};

struct StrictJsonNestingTooDeep {};

struct StrictJsonInvalidJson {};

struct StrictJsonResourceLimitExceeded {
    std::string detail;
};

using StrictJsonError = std::variant<StrictJsonNestingTooDeep, StrictJsonInvalidJson,
                                     StrictJsonDuplicateKey, StrictJsonResourceLimitExceeded>;

// All limits are optional because manifests retain their existing strict-JSON behavior.
struct StrictJsonResourceLimits {
    std::optional<std::size_t> maximum_nodes;
    std::optional<std::size_t> maximum_object_members;
    std::optional<std::size_t> maximum_decoded_string_bytes;
    std::optional<std::size_t> maximum_key_bytes;
    std::optional<std::size_t> maximum_containers;
    std::optional<std::size_t> maximum_discovery_warnings;
    std::optional<std::size_t> maximum_not_exposed_metrics;
    std::optional<std::size_t> maximum_unavailable_sources;
    std::optional<std::size_t> maximum_unavailable_metrics;
    std::optional<std::size_t> maximum_unavailable_evidence;
    std::optional<std::size_t> maximum_findings;
    std::optional<std::size_t> maximum_finding_evidence;
};

template <class... Handlers> struct Overloaded : Handlers... {
    using Handlers::operator()...;
};
template <class... Handlers> Overloaded(Handlers...) -> Overloaded<Handlers...>;

[[nodiscard]] std::string append_json_member(std::string_view object_path, std::string_view key);

// Parses untrusted JSON while enforcing limits that a completed JSON DOM cannot recover.
[[nodiscard]] std::expected<nlohmann::ordered_json, StrictJsonError>
parse_strict_json(std::string_view text);

[[nodiscard]] std::expected<nlohmann::ordered_json, StrictJsonError>
parse_strict_json(std::string_view text, const StrictJsonResourceLimits &limits);

} // namespace memoptima::detail

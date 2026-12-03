#pragma once

#include <expected>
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

using StrictJsonError =
    std::variant<StrictJsonNestingTooDeep, StrictJsonInvalidJson, StrictJsonDuplicateKey>;

template <class... Handlers> struct Overloaded : Handlers... {
    using Handlers::operator()...;
};
template <class... Handlers> Overloaded(Handlers...) -> Overloaded<Handlers...>;

[[nodiscard]] std::string append_json_member(std::string_view object_path, std::string_view key);

// Parses untrusted JSON while enforcing limits that a completed JSON DOM cannot recover.
[[nodiscard]] std::expected<nlohmann::ordered_json, StrictJsonError>
parse_strict_json(std::string_view text);

} // namespace memoptima::detail

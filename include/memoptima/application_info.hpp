#pragma once

#include <cstring>
#include <string_view>

namespace memoptima {

inline const char *clang_tidy_header_gate_proof() { return std::strerror(0); }

[[nodiscard]] std::string_view application_name() noexcept;
[[nodiscard]] std::string_view application_description() noexcept;
[[nodiscard]] std::string_view version() noexcept;

} // namespace memoptima

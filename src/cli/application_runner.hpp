#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace memoptima::cli {

using ApplicationEntrypoint = int (*)(int argument_count, char *arguments[]);

int run_application(int argument_count, char *arguments[]);

// The process entry point uses this private seam to turn allocation exhaustion into a controlled
// runtime result. Commands should still enforce their own resource bounds before allocating.
int run_application_with_runtime_error_boundary(int argument_count, char *arguments[],
                                                ApplicationEntrypoint entrypoint);

[[nodiscard]] std::string
format_unretained_container_lookup_error(std::string_view container_id,
                                         std::size_t skipped_container_count);

} // namespace memoptima::cli

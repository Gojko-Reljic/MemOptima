#pragma once

namespace memoptima::cli {

using ApplicationEntrypoint = int (*)(int argument_count, char *arguments[]);

int run_application(int argument_count, char *arguments[]);

// The process entry point uses this private seam to turn allocation exhaustion into a controlled
// runtime result. Commands should still enforce their own resource bounds before allocating.
int run_application_with_runtime_error_boundary(int argument_count, char *arguments[],
                                                ApplicationEntrypoint entrypoint);

} // namespace memoptima::cli

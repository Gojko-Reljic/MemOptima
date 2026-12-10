#include "cli/application_runner.hpp"

int main(int argument_count, char *arguments[]) {
    return memoptima::cli::run_application_with_runtime_error_boundary(
        argument_count, arguments, memoptima::cli::run_application);
}

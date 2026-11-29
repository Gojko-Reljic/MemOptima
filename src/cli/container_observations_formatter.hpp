#pragma once

#include <memoptima/container_observation_summary.hpp>

#include <string>

namespace memoptima::cli {

[[nodiscard]] std::string
format_container_observation_scan_result(const ContainerObservationScanResult &result);

} // namespace memoptima::cli

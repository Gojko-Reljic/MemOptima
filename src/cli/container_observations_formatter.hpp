#pragma once

#include <memoptima/container_observation_summary.hpp>

#include <string>
#include <string_view>

namespace memoptima::cli {

[[nodiscard]] std::string
format_container_observation_scan_result(const ContainerObservationScanResult &result,
                                         std::string_view scan_observation_window);

[[nodiscard]] std::string
format_container_observation_detail(const ContainerObservationSummary &container,
                                    std::string_view scan_observation_window);

} // namespace memoptima::cli

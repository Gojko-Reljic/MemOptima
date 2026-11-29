#pragma once

#include <memoptima/docker_container_assessment.hpp>

#include <string>
#include <string_view>

namespace memoptima::cli {

[[nodiscard]] std::string
format_docker_container_assessment_scan_result(const DockerContainerAssessmentScanResult &result);
[[nodiscard]] std::string
format_docker_container_assessment_detail(const DockerContainerAssessment &assessment,
                                          std::string_view scan_observation_window);

} // namespace memoptima::cli

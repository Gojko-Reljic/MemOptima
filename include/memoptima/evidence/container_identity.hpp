#pragma once

#include <compare>
#include <string>

namespace memoptima::evidence {

struct ContainerIdentity {
    std::string container_id;
    std::string cgroup_path;

    [[nodiscard]] auto operator<=>(const ContainerIdentity &) const = default;
};

} // namespace memoptima::evidence

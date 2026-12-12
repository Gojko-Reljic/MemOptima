#include <memoptima/evidence/container_identity.hpp>
#include <memoptima/forecast_evaluation/forecast_evaluation_analyzer.hpp>
#include <memoptima/trends/evidence_session_catalog.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <type_traits>
#include <vector>

namespace memoptima::evidence {
namespace {

static_assert(std::is_same_v<trends::TrendContainerIdentity, ContainerIdentity>);
static_assert(std::is_same_v<forecast_evaluation::ContainerIdentity, ContainerIdentity>);

TEST(ContainerIdentity, ComparesTheIdentifierBeforeTheCgroupPath) {
    std::vector<ContainerIdentity> identities{{.container_id = "b", .cgroup_path = "/docker/a"},
                                              {.container_id = "a", .cgroup_path = "/docker/z"},
                                              {.container_id = "a", .cgroup_path = "/docker/a"}};

    std::ranges::sort(identities);

    EXPECT_EQ(identities[0], (ContainerIdentity{.container_id = "a", .cgroup_path = "/docker/a"}));
    EXPECT_EQ(identities[1], (ContainerIdentity{.container_id = "a", .cgroup_path = "/docker/z"}));
    EXPECT_EQ(identities[2], (ContainerIdentity{.container_id = "b", .cgroup_path = "/docker/a"}));
}

TEST(ContainerIdentity, RequiresBothIdentityFieldsForEquality) {
    const ContainerIdentity identity{.container_id = "a", .cgroup_path = "/docker/a"};

    EXPECT_EQ(identity, (ContainerIdentity{.container_id = "a", .cgroup_path = "/docker/a"}));
    EXPECT_NE(identity, (ContainerIdentity{.container_id = "a", .cgroup_path = "/docker/b"}));
    EXPECT_NE(identity, (ContainerIdentity{.container_id = "b", .cgroup_path = "/docker/a"}));
}

} // namespace
} // namespace memoptima::evidence

#include "linux/cgroup_v2/mountinfo_parser.hpp"

#include <memoptima/sampling/output_contract.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <string_view>

namespace memoptima::linux::detail {
namespace {

TEST(MountInfoParser, FindsTheUniqueUnifiedCgroupV2Root) {
    constexpr std::string_view mount_info =
        R"(21 29 0:27 / /sys rw,nosuid,nodev,noexec,relatime - sysfs sysfs rw
32 21 0:28 / /sys/fs/cgroup rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw
)";

    const auto result = parse_cgroup_v2_mount_point(mount_info);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, std::filesystem::path{"/sys/fs/cgroup"});
}

TEST(MountInfoParser, DecodesEscapedMountPointCharacters) {
    constexpr std::string_view mount_info =
        "32 21 0:28 / /custom\\040cgroup rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw\n";

    const auto result = parse_cgroup_v2_mount_point(mount_info);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, std::filesystem::path{"/custom cgroup"});
}

TEST(MountInfoParser, IgnoresCgroupV2BindMounts) {
    constexpr std::string_view mount_info =
        R"(32 21 0:28 / /sys/fs/cgroup rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw
33 21 0:28 /docker /run/cgroup-bind rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw
)";

    const auto result = parse_cgroup_v2_mount_point(mount_info);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, std::filesystem::path{"/sys/fs/cgroup"});
}

TEST(MountInfoParser, AcceptsUnrelatedEmptySourcesAroundAUnifiedRoot) {
    constexpr std::string_view mount_info =
        "20 21 0:20 / /tmp rw - tmpfs  rw,seclabel,size=1024k,uid=1000,gid=1000,inode64\n"
        "21 29 0:27 / /sys rw - sysfs none rw\n"
        "32 21 0:28 / /sys/fs/cgroup rw - cgroup2 cgroup rw\n"
        "33 21 0:29 / /run rw - tmpfs  rw";

    const auto result = parse_cgroup_v2_mount_point(mount_info);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, std::filesystem::path{"/sys/fs/cgroup"});
}

TEST(MountInfoParser, UnrelatedEmptySourceDoesNotSupplyARoot) {
    const auto result = parse_cgroup_v2_mount_point("20 21 0:20 / /tmp rw - tmpfs  rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::cgroup_v2_not_found);
}

TEST(MountInfoParser, DetectsSecondRootAfterUnrelatedEmptySource) {
    const auto result =
        parse_cgroup_v2_mount_point("32 21 0:28 / /sys/fs/cgroup rw - cgroup2 cgroup rw\n"
                                    "20 21 0:20 / /tmp rw - tmpfs  rw\n"
                                    "33 21 0:29 / /alternate rw - cgroup2 cgroup rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::ambiguous_cgroup_v2_mount);
}

TEST(MountInfoParser, RejectsMalformedRecordsAndEmptyCgroupSourcesAfterAValidRoot) {
    const std::string root = "32 21 0:28 / /sys/fs/cgroup rw - cgroup2 cgroup rw\n";
    for (const auto *record : {
             "20 21 0:20 / /tmp rw tmpfs  rw",
             "20 21 0:20 / /tmp - tmpfs  rw",
             "20 21 0:20 / /tmp rw - ",
             "20 21 0:20 / /tmp rw - tmpfs  ",
             "20 21 0:20 / /tmp rw - tmpfs rw",
             "20 21 0:20 / /tmp rw - tmpfs none",
             "20 21 0:20 / /tmp rw - tmpfs\t\trw",
             "20 21 0:20 / /tmp rw - tmpfs   rw",
             "20 21 0:20 / /tmp rw -  tmpfs  rw",
             "20 21 0:20 / /tmp rw - tmpfs  rw ",
             "20 21 0:20 / /tmp rw - cgroup2  rw",
             "20 21 0:20 /docker /tmp rw - cgroup2  rw",
         }) {
        SCOPED_TRACE(record);
        const auto result = parse_cgroup_v2_mount_point(root + record);
        ASSERT_FALSE(result.has_value());
        EXPECT_EQ(result.error().code, MountInfoParseErrorCode::invalid_format);
    }
}

TEST(MountInfoParser, RejectsMissingSeparator) {
    const auto result =
        parse_cgroup_v2_mount_point("32 21 0:28 / /sys/fs/cgroup cgroup2 cgroup rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::invalid_format);
}

TEST(MountInfoParser, RejectsInvalidEscapeSequence) {
    const auto result = parse_cgroup_v2_mount_point(
        "32 21 0:28 / /custom\\04 rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::invalid_escape_sequence);
}

TEST(MountInfoParser, AcceptsTheLongestSupportedCgroupRoot) {
    const std::string root = "/" + std::string(sampling::kSamplingMaximumCgroupRootBytes - 1U, 'a');
    const auto result =
        parse_cgroup_v2_mount_point("32 21 0:28 / " + root + " rw - cgroup2 cgroup rw\n");

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, root);
}

TEST(MountInfoParser, RejectsACgroupRootBeyondTheEvidenceOutputLimit) {
    const std::string root = "/" + std::string(sampling::kSamplingMaximumCgroupRootBytes, 'a');
    const auto result =
        parse_cgroup_v2_mount_point("32 21 0:28 / " + root + " rw - cgroup2 cgroup rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::invalid_format);
}

TEST(MountInfoParser, RejectsACgroupRootWhoseJsonEscapedPathExceedsTheLimit) {
    std::string root = "/" + std::string(sampling::kSamplingMaximumCgroupRootBytes - 1U, 'a');
    root.back() = '"';
    const auto result =
        parse_cgroup_v2_mount_point("32 21 0:28 / " + root + " rw - cgroup2 cgroup rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::invalid_format);
}

TEST(MountInfoParser, RejectsAnInvalidUtf8CgroupRoot) {
    const auto result =
        parse_cgroup_v2_mount_point("32 21 0:28 / /sys/fs/cgroup\\377 rw - cgroup2 cgroup rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::invalid_format);
}

TEST(MountInfoParser, RejectsWhenNoUnifiedCgroupV2RootExists) {
    const auto result = parse_cgroup_v2_mount_point(
        "32 21 0:28 / /sys/fs/cgroup rw,nosuid,nodev,noexec,relatime - tmpfs tmpfs rw\n");

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::cgroup_v2_not_found);
}

TEST(MountInfoParser, RejectsAmbiguousUnifiedCgroupV2Roots) {
    constexpr std::string_view mount_info =
        R"(32 21 0:28 / /sys/fs/cgroup rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw
33 21 0:29 / /alternate/cgroup rw,nosuid,nodev,noexec,relatime - cgroup2 cgroup rw
)";

    const auto result = parse_cgroup_v2_mount_point(mount_info);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, MountInfoParseErrorCode::ambiguous_cgroup_v2_mount);
}

} // namespace
} // namespace memoptima::linux::detail

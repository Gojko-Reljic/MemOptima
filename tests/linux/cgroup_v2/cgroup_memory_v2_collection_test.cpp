#include <memoptima/linux/cgroup_memory_v2_collection.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace memoptima::linux {
namespace {

TEST(CgroupMemoryV2CollectionContract, AssignsEveryMetricToItsSingleSource) {
    constexpr std::array expected{
        CgroupMemoryV2Source::memory_current,      CgroupMemoryV2Source::memory_min,
        CgroupMemoryV2Source::memory_low,          CgroupMemoryV2Source::memory_high,
        CgroupMemoryV2Source::memory_max,          CgroupMemoryV2Source::memory_peak,
        CgroupMemoryV2Source::memory_events,       CgroupMemoryV2Source::memory_events,
        CgroupMemoryV2Source::memory_events,       CgroupMemoryV2Source::memory_events,
        CgroupMemoryV2Source::memory_events,       CgroupMemoryV2Source::memory_events,
        CgroupMemoryV2Source::memory_events_local, CgroupMemoryV2Source::memory_events_local,
        CgroupMemoryV2Source::memory_events_local, CgroupMemoryV2Source::memory_events_local,
        CgroupMemoryV2Source::memory_events_local, CgroupMemoryV2Source::memory_events_local,
        CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
        CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
        CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
        CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
        CgroupMemoryV2Source::memory_stat,         CgroupMemoryV2Source::memory_stat,
        CgroupMemoryV2Source::memory_swap_current, CgroupMemoryV2Source::memory_swap_high,
        CgroupMemoryV2Source::memory_swap_max,     CgroupMemoryV2Source::memory_swap_peak,
        CgroupMemoryV2Source::memory_swap_events,  CgroupMemoryV2Source::memory_swap_events,
        CgroupMemoryV2Source::memory_swap_events,  CgroupMemoryV2Source::memory_pressure,
        CgroupMemoryV2Source::memory_pressure,
    };

    static_assert(expected.size() == kCgroupMemoryV2MetricCount);
    for (std::size_t index{}; index < expected.size(); ++index) {
        const auto metric = static_cast<CgroupMemoryV2Metric>(index);
        EXPECT_EQ(cgroup_memory_v2_metric_source(metric), expected[index]);
    }
    EXPECT_TRUE(cgroup_memory_v2_metric_accepts_unlimited(CgroupMemoryV2Metric::min_bytes));
    EXPECT_TRUE(cgroup_memory_v2_metric_accepts_unlimited(CgroupMemoryV2Metric::swap_max_bytes));
    EXPECT_FALSE(cgroup_memory_v2_metric_accepts_unlimited(CgroupMemoryV2Metric::peak_bytes));
}

class CgroupMemoryV2CollectionTest : public testing::Test {
  protected:
    struct FixtureFile {
        std::string_view name;
        std::string_view contents;
    };

    void SetUp() override {
        root_ = std::filesystem::temp_directory_path() /
                ("memoptima-cgroup-memory-v2-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root_ / "container");
    }

    void TearDown() override { std::filesystem::remove_all(root_); }

    void write(const FixtureFile &file) const {
        std::ofstream output{root_ / "container" / std::string{file.name}};
        output << file.contents;
    }

    void write_valid_sources() const {
        write({.name = "memory.current", .contents = "1\n"});
        write({.name = "memory.min", .contents = "max\n"});
        write({.name = "memory.low", .contents = "2\n"});
        write({.name = "memory.high", .contents = "max\n"});
        write({.name = "memory.max", .contents = "3\n"});
        write({.name = "memory.peak", .contents = "4\n"});
        constexpr std::string_view events{
            "low 1\nhigh 2\nmax 3\noom 4\noom_kill 5\noom_group_kill 6\n"};
        write({.name = "memory.events", .contents = events});
        write({.name = "memory.events.local", .contents = events});
        write({.name = "memory.stat",
               .contents =
                   "anon 1\nfile 2\ninactive_file 3\nactive_file 4\nshmem 5\nfile_dirty "
                   "6\nfile_writeback "
                   "7\nworkingset_refault_anon 8\nworkingset_refault_file 9\npgmajfault 10\n"});
        write({.name = "memory.swap.current", .contents = "5\n"});
        write({.name = "memory.swap.high", .contents = "max\n"});
        write({.name = "memory.swap.max", .contents = "6\n"});
        write({.name = "memory.swap.peak", .contents = "7\n"});
        write({.name = "memory.swap.events", .contents = "high 1\nmax 2\nfail 3\n"});
        write({.name = "memory.pressure",
               .contents = "some avg10=0.01 avg60=0.02 avg300=0.03 total=4\nfull avg10=0.05 "
                           "avg60=0.06 avg300=0.07 total=8\n"});
    }

    std::filesystem::path root_;
};

TEST_F(CgroupMemoryV2CollectionTest, ReturnsFinalizedValuesAndStates) {
    write_valid_sources();

    const auto collection = collect_cgroup_memory_v2(root_, "container");

    ASSERT_TRUE(collection.has_value());
    for (const auto &source : collection->sources)
        EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceAvailable>(source));
    EXPECT_EQ(std::get<std::uint64_t>(*collection->at(CgroupMemoryV2Metric::current_bytes)), 1U);
    EXPECT_EQ(
        std::get<CgroupMemoryV2MemoryLimit>(*collection->at(CgroupMemoryV2Metric::min_bytes)).kind,
        CgroupMemoryV2MemoryLimitKind::unlimited);
    EXPECT_EQ(
        std::get<CgroupMemoryV2PsiMeasurement>(*collection->at(CgroupMemoryV2Metric::psi_full))
            .total_microseconds,
        8U);
}

TEST_F(CgroupMemoryV2CollectionTest, FinalizesAnOptionalMissingFileAsNotExposed) {
    write_valid_sources();
    std::filesystem::remove(root_ / "container" / "memory.min");

    const auto collection = collect_cgroup_memory_v2(root_, "container");

    ASSERT_TRUE(collection.has_value());
    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceNotExposed>(
        collection->at(CgroupMemoryV2Source::memory_min)));
    EXPECT_FALSE(collection->at(CgroupMemoryV2Metric::min_bytes).has_value());
}

TEST_F(CgroupMemoryV2CollectionTest, KeepsAValidSourceAvailableWhenOneKeyIsNotExposed) {
    write_valid_sources();
    write({.name = "memory.events", .contents = "low 1\nhigh 2\nmax 3\noom 4\noom_kill 5\n"});

    const auto collection = collect_cgroup_memory_v2(root_, "container");

    ASSERT_TRUE(collection.has_value());
    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceAvailable>(
        collection->at(CgroupMemoryV2Source::memory_events)));
    EXPECT_FALSE(collection->at(CgroupMemoryV2Metric::events_oom_group_kill).has_value());
}

TEST_F(CgroupMemoryV2CollectionTest, MakesAParsedSourceUnavailableWhenItsSyntaxIsInvalid) {
    write_valid_sources();
    write({.name = "memory.stat", .contents = "anon invalid\n"});

    const auto collection = collect_cgroup_memory_v2(root_, "container");

    ASSERT_TRUE(collection.has_value());
    const auto *source = std::get_if<CgroupMemoryV2SourceUnavailable>(
        &collection->at(CgroupMemoryV2Source::memory_stat));
    ASSERT_NE(source, nullptr);
    EXPECT_EQ(source->code, CgroupMemoryV2UnavailableSourceCode::invalid_syntax);
    EXPECT_FALSE(collection->at(CgroupMemoryV2Metric::stat_anonymous_bytes).has_value());
}

TEST_F(CgroupMemoryV2CollectionTest, DistinguishesInvalidPathsFromMissingValidDirectories) {
    const auto invalid = collect_cgroup_memory_v2(root_, "../container");
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error(), CgroupMemoryV2PathError::invalid_relative_path);

    const auto missing = collect_cgroup_memory_v2(root_, "missing");
    ASSERT_TRUE(missing.has_value());
    for (const auto &state : missing->sources) {
        const auto *source = std::get_if<CgroupMemoryV2SourceUnavailable>(&state);
        ASSERT_NE(source, nullptr);
        EXPECT_EQ(source->code, CgroupMemoryV2UnavailableSourceCode::not_found);
    }
}

} // namespace
} // namespace memoptima::linux

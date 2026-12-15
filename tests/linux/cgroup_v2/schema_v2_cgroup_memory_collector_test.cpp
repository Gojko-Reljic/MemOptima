#include "linux/cgroup_v2/schema_v2_cgroup_memory_collector.hpp"

#include <memoptima/sampling/output_contract.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace memoptima::linux::detail {
namespace {

class ScriptedSourceReader final : public CgroupMemoryV2SourceReader {
  public:
    struct ReadResult {
        std::optional<std::string> contents;
        int error_number{};
    };

    [[nodiscard]] std::expected<void, int>
    open_directory(const CgroupMemoryV2Directory &) override {
        if (directory_error_number_ != 0)
            return std::unexpected(directory_error_number_);
        return {};
    }

    [[nodiscard]] std::expected<std::string, int> read_source(const std::string_view source_name,
                                                              std::size_t) override {
        read_calls_.emplace_back(source_name);
        auto &results = scripted_results_[std::string{source_name}];
        std::size_t &index = result_indices_[std::string{source_name}];
        if (index == results.size())
            return std::string{"1\n"};
        const ReadResult &result = results[index++];
        if (!result.contents.has_value())
            return std::unexpected(result.error_number);
        return *result.contents;
    }

    void fail_directory(const int error_number) { directory_error_number_ = error_number; }

    void append_success(std::string_view source_name, std::string contents) {
        scripted_results_[std::string{source_name}].push_back(
            ReadResult{.contents = std::move(contents)});
    }

    void append_failure(const std::string_view source_name, const int error_number) {
        scripted_results_[std::string{source_name}].push_back(
            ReadResult{.contents = std::nullopt, .error_number = error_number});
    }

    [[nodiscard]] std::size_t read_call_count(std::string_view source_name) const {
        return static_cast<std::size_t>(std::ranges::count(read_calls_, source_name));
    }

    [[nodiscard]] std::size_t total_read_call_count() const { return read_calls_.size(); }

  private:
    int directory_error_number_{};
    std::map<std::string, std::vector<ReadResult>, std::less<>> scripted_results_;
    std::map<std::string, std::size_t, std::less<>> result_indices_;
    std::vector<std::string> read_calls_;
};

class SchemaV2CgroupMemoryCollectorFilesystemTest : public testing::Test {
  protected:
    struct FixtureFile {
        std::string_view name;
        std::string_view contents;
    };

    void SetUp() override {
        root_ = std::filesystem::temp_directory_path() /
                ("memoptima-schema-v2-collector-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root_ / "container");
    }

    void TearDown() override { std::filesystem::remove_all(root_); }

    void write_file(const FixtureFile &file) const {
        std::ofstream output{root_ / "container" / std::string{file.name}};
        output << file.contents;
    }

    std::filesystem::path root_;
};

TEST(SchemaV2CgroupMemoryCollector, DefinesTheFifteenSourceNamesInAdrOrder) {
    constexpr std::array sources{
        CgroupMemoryV2Source::memory_current,   CgroupMemoryV2Source::memory_min,
        CgroupMemoryV2Source::memory_low,       CgroupMemoryV2Source::memory_high,
        CgroupMemoryV2Source::memory_max,       CgroupMemoryV2Source::memory_peak,
        CgroupMemoryV2Source::memory_events,    CgroupMemoryV2Source::memory_events_local,
        CgroupMemoryV2Source::memory_stat,      CgroupMemoryV2Source::memory_swap_current,
        CgroupMemoryV2Source::memory_swap_high, CgroupMemoryV2Source::memory_swap_max,
        CgroupMemoryV2Source::memory_swap_peak, CgroupMemoryV2Source::memory_swap_events,
        CgroupMemoryV2Source::memory_pressure,
    };
    constexpr std::array<std::string_view, sources.size()> names{
        "memory.current",   "memory.min",          "memory.low",       "memory.high",
        "memory.max",       "memory.peak",         "memory.events",    "memory.events.local",
        "memory.stat",      "memory.swap.current", "memory.swap.high", "memory.swap.max",
        "memory.swap.peak", "memory.swap.events",  "memory.pressure",
    };

    for (std::size_t index{}; index < sources.size(); ++index) {
        EXPECT_EQ(cgroup_memory_v2_source_name(sources[index]), names[index]);
        EXPECT_EQ(cgroup_memory_v2_source_from_name(names[index]), sources[index]);
    }
}

TEST(SchemaV2CgroupMemoryCollector, DefinesTheSevenUnavailableSourceCodes) {
    constexpr std::array codes{
        CgroupMemoryV2UnavailableSourceCode::not_found,
        CgroupMemoryV2UnavailableSourceCode::permission_denied,
        CgroupMemoryV2UnavailableSourceCode::read_failed,
        CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded,
        CgroupMemoryV2UnavailableSourceCode::invalid_syntax,
        CgroupMemoryV2UnavailableSourceCode::duplicate_key,
        CgroupMemoryV2UnavailableSourceCode::numeric_overflow,
    };
    constexpr std::array<std::string_view, codes.size()> names{
        "not_found",      "permission_denied", "read_failed",      "size_limit_exceeded",
        "invalid_syntax", "duplicate_key",     "numeric_overflow",
    };

    for (std::size_t index{}; index < codes.size(); ++index) {
        EXPECT_EQ(cgroup_memory_v2_unavailable_source_code_name(codes[index]), names[index]);
        EXPECT_EQ(cgroup_memory_v2_unavailable_source_code_from_name(names[index]), codes[index]);
    }
}

TEST(SchemaV2CgroupMemoryCollector, MapsReadErrnosToTheCanonicalDiagnosticCodes) {
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(ENOENT),
              CgroupMemoryV2UnavailableSourceCode::not_found);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EACCES),
              CgroupMemoryV2UnavailableSourceCode::permission_denied);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EPERM),
              CgroupMemoryV2UnavailableSourceCode::permission_denied);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EIO),
              CgroupMemoryV2UnavailableSourceCode::read_failed);
    EXPECT_EQ(map_cgroup_memory_v2_read_errno(EFBIG),
              CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded);
}

TEST(SchemaV2CgroupMemoryCollector, ReclassifiesOnlyProvisionalSourcesWhenCgroupDisappears) {
    ScriptedSourceReader reader;
    reader.append_success("memory.current", "100\n");
    reader.append_failure("memory.current", EIO);
    reader.append_failure("memory.min", EOPNOTSUPP);

    const CgroupMemoryV2CollectedSources collected = collect_cgroup_memory_v2_sources(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "container"});

    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceContents>(
        collected.at(CgroupMemoryV2Source::memory_current)));
    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceContents>(
        collected.at(CgroupMemoryV2Source::memory_low)));
    const auto *minimum = std::get_if<CgroupMemoryV2RawSourceUnavailable>(
        &collected.at(CgroupMemoryV2Source::memory_min));
    ASSERT_NE(minimum, nullptr);
    EXPECT_EQ(minimum->code, CgroupMemoryV2UnavailableSourceCode::read_failed);
    EXPECT_EQ(reader.read_call_count("memory.current"), 2U);
}

TEST(SchemaV2CgroupMemoryCollector, DoesNotInferNotExposedWhenInitialCurrentReadFails) {
    ScriptedSourceReader reader;
    reader.append_failure("memory.current", EACCES);
    reader.append_failure("memory.min", ENOENT);

    const CgroupMemoryV2CollectedSources collected = collect_cgroup_memory_v2_sources(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "container"});

    const auto *current = std::get_if<CgroupMemoryV2RawSourceUnavailable>(
        &collected.at(CgroupMemoryV2Source::memory_current));
    const auto *minimum = std::get_if<CgroupMemoryV2RawSourceUnavailable>(
        &collected.at(CgroupMemoryV2Source::memory_min));
    ASSERT_NE(current, nullptr);
    ASSERT_NE(minimum, nullptr);
    EXPECT_EQ(current->code, CgroupMemoryV2UnavailableSourceCode::permission_denied);
    EXPECT_EQ(minimum->code, CgroupMemoryV2UnavailableSourceCode::not_found);
    EXPECT_EQ(reader.read_call_count("memory.current"), 1U);
}

TEST(SchemaV2CgroupMemoryCollector, MakesEverySourceUnavailableWhenDirectoryCannotBeOpened) {
    ScriptedSourceReader reader;
    reader.fail_directory(EACCES);

    const CgroupMemoryV2CollectedSources collected = collect_cgroup_memory_v2_sources(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "container"});

    for (const CgroupMemoryV2SourceRead &read : collected.reads) {
        const auto *unavailable = std::get_if<CgroupMemoryV2RawSourceUnavailable>(&read);
        ASSERT_NE(unavailable, nullptr);
        EXPECT_EQ(unavailable->code, CgroupMemoryV2UnavailableSourceCode::permission_denied);
    }
}

TEST(SchemaV2CgroupMemoryCollector, FinalizesOptionalSourcesBeforeExposingTheCollection) {
    ScriptedSourceReader reader;
    reader.append_success("memory.current", "100\n");
    reader.append_success("memory.current", "101\n");
    reader.append_failure("memory.min", ENOENT);

    const auto collection = collect_cgroup_memory_v2(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "container"});

    ASSERT_TRUE(collection.has_value());
    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceNotExposed>(
        collection->at(CgroupMemoryV2Source::memory_min)));
    EXPECT_FALSE(collection->at(CgroupMemoryV2Metric::min_bytes).has_value());
}

TEST(SchemaV2CgroupMemoryCollector, ReclassifiesOnlyProvisionalSourcesWhenFinalCurrentReadFails) {
    ScriptedSourceReader reader;
    reader.append_success("memory.current", "100\n");
    reader.append_failure("memory.current", EIO);
    reader.append_failure("memory.min", ENOENT);

    const auto collection = collect_cgroup_memory_v2(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "container"});

    ASSERT_TRUE(collection.has_value());
    const auto *minimum = std::get_if<CgroupMemoryV2SourceUnavailable>(
        &collection->at(CgroupMemoryV2Source::memory_min));
    ASSERT_NE(minimum, nullptr);
    EXPECT_EQ(minimum->code, CgroupMemoryV2UnavailableSourceCode::read_failed);
    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceAvailable>(
        collection->at(CgroupMemoryV2Source::memory_low)));
}

TEST(SchemaV2CgroupMemoryCollector, RetainsEachReadDiagnosticWhenInitialCurrentReadFails) {
    ScriptedSourceReader reader;
    reader.append_failure("memory.current", EACCES);
    reader.append_failure("memory.min", ENOENT);

    const auto collection = collect_cgroup_memory_v2(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "container"});

    ASSERT_TRUE(collection.has_value());
    const auto *current = std::get_if<CgroupMemoryV2SourceUnavailable>(
        &collection->at(CgroupMemoryV2Source::memory_current));
    const auto *minimum = std::get_if<CgroupMemoryV2SourceUnavailable>(
        &collection->at(CgroupMemoryV2Source::memory_min));
    ASSERT_NE(current, nullptr);
    ASSERT_NE(minimum, nullptr);
    EXPECT_EQ(current->code, CgroupMemoryV2UnavailableSourceCode::permission_denied);
    EXPECT_EQ(minimum->code, CgroupMemoryV2UnavailableSourceCode::not_found);
    EXPECT_EQ(reader.read_call_count("memory.current"), 1U);
}

TEST(SchemaV2CgroupMemoryCollector, RejectsInvalidPathWithoutReadingAnySource) {
    ScriptedSourceReader reader;

    const auto collection = collect_cgroup_memory_v2(
        reader, {.cgroup_root = "/cgroup", .relative_cgroup_path = "../container"});

    ASSERT_FALSE(collection.has_value());
    EXPECT_EQ(collection.error(), CgroupMemoryV2PathError::invalid_relative_path);
    EXPECT_EQ(reader.total_read_call_count(), 0U);
}

TEST_F(SchemaV2CgroupMemoryCollectorFilesystemTest, ReadsRegularFilesWithoutFollowingSymlinks) {
    write_file({.name = "memory.current", .contents = "100\n"});
    std::filesystem::create_symlink("memory.current", root_ / "container" / "memory.min");

    const CgroupMemoryV2CollectedSources collected = collect_cgroup_memory_v2_sources(
        {.cgroup_root = root_, .relative_cgroup_path = "container"});

    const auto *current = std::get_if<CgroupMemoryV2SourceContents>(
        &collected.at(CgroupMemoryV2Source::memory_current));
    const auto *minimum = std::get_if<CgroupMemoryV2RawSourceUnavailable>(
        &collected.at(CgroupMemoryV2Source::memory_min));
    ASSERT_NE(current, nullptr);
    ASSERT_NE(minimum, nullptr);
    EXPECT_EQ(current->text, "100\n");
    EXPECT_EQ(minimum->code, CgroupMemoryV2UnavailableSourceCode::read_failed);
}

TEST_F(SchemaV2CgroupMemoryCollectorFilesystemTest, EnforcesTheMetricFileSizeLimit) {
    write_file({.name = "memory.current",
                .contents = std::string(sampling::kSamplingMaximumCgroupMetricFileBytes, '1')});
    const CgroupMemoryV2CollectedSources at_limit = collect_cgroup_memory_v2_sources(
        {.cgroup_root = root_, .relative_cgroup_path = "container"});
    EXPECT_TRUE(std::holds_alternative<CgroupMemoryV2SourceContents>(
        at_limit.at(CgroupMemoryV2Source::memory_current)));

    write_file(
        {.name = "memory.current",
         .contents = std::string(sampling::kSamplingMaximumCgroupMetricFileBytes + 1U, '1')});
    const CgroupMemoryV2CollectedSources beyond_limit = collect_cgroup_memory_v2_sources(
        {.cgroup_root = root_, .relative_cgroup_path = "container"});
    const auto *current = std::get_if<CgroupMemoryV2RawSourceUnavailable>(
        &beyond_limit.at(CgroupMemoryV2Source::memory_current));
    ASSERT_NE(current, nullptr);
    EXPECT_EQ(current->code, CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded);
}

} // namespace
} // namespace memoptima::linux::detail

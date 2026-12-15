#include "linux/cgroup_v2/schema_v2_cgroup_memory_collector.hpp"

#include <memoptima/sampling/output_contract.hpp>

#include <array>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace memoptima::linux::detail {
namespace {

template <typename Value> struct NamedValue {
    Value value;
    std::string_view name;
};

constexpr std::array kSources{
    NamedValue{CgroupMemoryV2Source::memory_current, "memory.current"},
    NamedValue{CgroupMemoryV2Source::memory_min, "memory.min"},
    NamedValue{CgroupMemoryV2Source::memory_low, "memory.low"},
    NamedValue{CgroupMemoryV2Source::memory_high, "memory.high"},
    NamedValue{CgroupMemoryV2Source::memory_max, "memory.max"},
    NamedValue{CgroupMemoryV2Source::memory_peak, "memory.peak"},
    NamedValue{CgroupMemoryV2Source::memory_events, "memory.events"},
    NamedValue{CgroupMemoryV2Source::memory_events_local, "memory.events.local"},
    NamedValue{CgroupMemoryV2Source::memory_stat, "memory.stat"},
    NamedValue{CgroupMemoryV2Source::memory_swap_current, "memory.swap.current"},
    NamedValue{CgroupMemoryV2Source::memory_swap_high, "memory.swap.high"},
    NamedValue{CgroupMemoryV2Source::memory_swap_max, "memory.swap.max"},
    NamedValue{CgroupMemoryV2Source::memory_swap_peak, "memory.swap.peak"},
    NamedValue{CgroupMemoryV2Source::memory_swap_events, "memory.swap.events"},
    NamedValue{CgroupMemoryV2Source::memory_pressure, "memory.pressure"},
};

constexpr std::array kUnavailableCodes{
    NamedValue{CgroupMemoryV2UnavailableSourceCode::not_found, "not_found"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::permission_denied, "permission_denied"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::read_failed, "read_failed"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded, "size_limit_exceeded"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::invalid_syntax, "invalid_syntax"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::duplicate_key, "duplicate_key"},
    NamedValue{CgroupMemoryV2UnavailableSourceCode::numeric_overflow, "numeric_overflow"},
};

[[nodiscard]] constexpr std::size_t source_index(const CgroupMemoryV2Source source) {
    return static_cast<std::size_t>(source);
}

[[nodiscard]] constexpr bool is_optional_source(const CgroupMemoryV2Source source) {
    return source != CgroupMemoryV2Source::memory_current &&
           source != CgroupMemoryV2Source::memory_max &&
           source != CgroupMemoryV2Source::memory_events &&
           source != CgroupMemoryV2Source::memory_stat;
}

[[nodiscard]] bool is_provisionally_not_exposed_errno(const int error_number) noexcept {
    return error_number == ENOENT || error_number == EOPNOTSUPP;
}

class FileDescriptor {
  public:
    explicit FileDescriptor(const int descriptor) noexcept : descriptor_{descriptor} {}

    FileDescriptor(const FileDescriptor &) = delete;
    FileDescriptor &operator=(const FileDescriptor &) = delete;

    FileDescriptor(FileDescriptor &&other) noexcept
        : descriptor_{std::exchange(other.descriptor_, -1)} {}

    FileDescriptor &operator=(FileDescriptor &&other) noexcept {
        if (this != &other) {
            close();
            descriptor_ = std::exchange(other.descriptor_, -1);
        }
        return *this;
    }

    ~FileDescriptor() { close(); }

    [[nodiscard]] int get() const noexcept { return descriptor_; }

  private:
    void close() noexcept {
        if (descriptor_ != -1)
            (void)::close(std::exchange(descriptor_, -1));
    }

    int descriptor_;
};

class OpenatCgroupMemoryV2SourceReader final : public CgroupMemoryV2SourceReader {
  public:
    [[nodiscard]] std::expected<void, int>
    open_directory(const CgroupMemoryV2Directory &directory) override {
        if (directory.relative_cgroup_path.empty() || directory.relative_cgroup_path.is_absolute())
            return std::unexpected(EINVAL);

        int descriptor =
            ::open(directory.cgroup_root.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
        if (descriptor == -1)
            return std::unexpected(errno);
        FileDescriptor current{descriptor};
        for (const auto &component : directory.relative_cgroup_path) {
            const std::string text = component.string();
            if (text.empty() || text == "." || text == "..")
                return std::unexpected(EINVAL);
            descriptor = ::openat(current.get(), text.c_str(),
                                  O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
            if (descriptor == -1)
                return std::unexpected(errno);
            current = FileDescriptor{descriptor};
        }
        directory_ = std::move(current);
        return {};
    }

    [[nodiscard]] std::expected<std::string, int>
    read_source(const std::string_view source_name, const std::size_t maximum_bytes) override {
        const std::string name{source_name};
        const int descriptor =
            ::openat(directory_.get(), name.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (descriptor == -1)
            return std::unexpected(errno);
        FileDescriptor file{descriptor};

        std::string contents;
        contents.reserve(std::min(maximum_bytes + 1U, std::string{}.max_size()));
        std::array<char, 4096> buffer{};
        while (true) {
            const std::size_t remaining = maximum_bytes + 1U - contents.size();
            const ssize_t count =
                ::read(file.get(), buffer.data(), std::min(buffer.size(), remaining));
            if (count == -1) {
                if (errno == EINTR)
                    continue;
                return std::unexpected(errno);
            }
            if (count == 0)
                return contents;
            contents.append(buffer.data(), static_cast<std::size_t>(count));
            if (contents.size() > maximum_bytes)
                return std::unexpected(EFBIG);
        }
    }

  private:
    FileDescriptor directory_{-1};
};

template <typename Value, std::size_t Size>
[[nodiscard]] std::string_view name_for(const std::array<NamedValue<Value>, Size> &values,
                                        Value value) {
    for (const auto &entry : values)
        if (entry.value == value)
            return entry.name;
    return {};
}

template <typename Value, std::size_t Size>
[[nodiscard]] std::optional<Value> value_for(const std::array<NamedValue<Value>, Size> &values,
                                             std::string_view name) {
    for (const auto &entry : values)
        if (entry.name == name)
            return entry.value;
    return std::nullopt;
}

} // namespace

std::string_view raw_cgroup_memory_v2_source_name(CgroupMemoryV2Source source) {
    return name_for(kSources, source);
}

std::optional<CgroupMemoryV2Source>
raw_cgroup_memory_v2_source_from_name(const std::string_view name) {
    return value_for(kSources, name);
}

std::string_view
raw_cgroup_memory_v2_unavailable_source_code_name(CgroupMemoryV2UnavailableSourceCode code) {
    return name_for(kUnavailableCodes, code);
}

std::optional<CgroupMemoryV2UnavailableSourceCode>
raw_cgroup_memory_v2_unavailable_source_code_from_name(const std::string_view name) {
    return value_for(kUnavailableCodes, name);
}

CgroupMemoryV2UnavailableSourceCode
raw_map_cgroup_memory_v2_read_errno(const int error_number) noexcept {
    if (error_number == ENOENT)
        return CgroupMemoryV2UnavailableSourceCode::not_found;
    if (error_number == EACCES || error_number == EPERM)
        return CgroupMemoryV2UnavailableSourceCode::permission_denied;
    if (error_number == EFBIG)
        return CgroupMemoryV2UnavailableSourceCode::size_limit_exceeded;
    return CgroupMemoryV2UnavailableSourceCode::read_failed;
}

const CgroupMemoryV2SourceRead &
CgroupMemoryV2CollectedSources::at(const CgroupMemoryV2Source source) const {
    return reads.at(source_index(source));
}

CgroupMemoryV2CollectedSources
collect_cgroup_memory_v2_sources(CgroupMemoryV2SourceReader &reader,
                                 const CgroupMemoryV2Directory &directory) {
    CgroupMemoryV2CollectedSources collected;
    const auto opened_directory = reader.open_directory(directory);
    if (!opened_directory.has_value()) {
        const CgroupMemoryV2RawSourceUnavailable unavailable{
            .code = raw_map_cgroup_memory_v2_read_errno(opened_directory.error())};
        std::ranges::fill(collected.reads, CgroupMemoryV2SourceRead{unavailable});
        return collected;
    }

    bool first_current_read_succeeded{};
    for (const auto &definition : kSources) {
        const auto source = definition.value;
        const auto read =
            reader.read_source(definition.name, sampling::kSamplingMaximumCgroupMetricFileBytes);
        if (read.has_value()) {
            if (source == CgroupMemoryV2Source::memory_current)
                first_current_read_succeeded = true;
            collected.reads[source_index(source)] = CgroupMemoryV2SourceContents{.text = *read};
            continue;
        }
        if (first_current_read_succeeded && is_optional_source(source) &&
            is_provisionally_not_exposed_errno(read.error())) {
            collected.reads[source_index(source)] = CgroupMemoryV2SourceProvisionallyNotExposed{};
            continue;
        }
        collected.reads[source_index(source)] = CgroupMemoryV2RawSourceUnavailable{
            .code = raw_map_cgroup_memory_v2_read_errno(read.error())};
    }

    if (!first_current_read_succeeded)
        return collected;

    const auto final_current =
        reader.read_source(raw_cgroup_memory_v2_source_name(CgroupMemoryV2Source::memory_current),
                           sampling::kSamplingMaximumCgroupMetricFileBytes);
    if (final_current.has_value())
        return collected;

    const CgroupMemoryV2RawSourceUnavailable unavailable{
        .code = raw_map_cgroup_memory_v2_read_errno(final_current.error())};
    for (auto &read : collected.reads)
        if (std::holds_alternative<CgroupMemoryV2SourceProvisionallyNotExposed>(read))
            read = unavailable;
    return collected;
}

CgroupMemoryV2CollectedSources
collect_cgroup_memory_v2_sources(const CgroupMemoryV2Directory &directory) {
    OpenatCgroupMemoryV2SourceReader reader;
    return collect_cgroup_memory_v2_sources(reader, directory);
}

} // namespace memoptima::linux::detail

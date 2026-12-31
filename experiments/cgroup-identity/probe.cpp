// Manual ADR-099 experiment. Build separately from MemOptima.
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <fcntl.h>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <limits>
#include <linux/magic.h>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace {
constexpr int directory = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
constexpr unsigned limit = 4096;

[[noreturn]] void fail(const char *where, int code = errno) {
    throw std::system_error(code, std::generic_category(), where);
}

struct Fd {
    int value;
    explicit Fd(int fd) : value(fd) {
        if (fd < 0)
            fail("open");
    }
    Fd(const Fd &) = delete;
    Fd(Fd &&other) noexcept : value(std::exchange(other.value, -1)) {}
    ~Fd() {
        if (value >= 0)
            ::close(value);
    }
};

struct Key {
    std::uint64_t mount, device, inode;
    bool operator==(const Key &) const = default;
};

Key key(int fd) {
    struct statx s{};
    constexpr unsigned fields = STATX_INO | STATX_MNT_ID;
    if (::statx(fd, "", AT_EMPTY_PATH, fields, &s))
        fail("statx");
    if ((s.stx_mask & fields) != fields)
        fail("scope", ENOTSUP);
    return {s.stx_mnt_id, (std::uint64_t{s.stx_dev_major} << 32) | s.stx_dev_minor, s.stx_ino};
}

struct Anchor {
    Fd fd;
    Key identity;
    explicit Anchor(int raw) : fd(raw), identity(key(fd.value)) {}
};

struct ScopeError : std::system_error {
    explicit ScopeError(const std::system_error &cause) : std::system_error(cause) {}
};

struct Scope {
    bool fixture;
    Anchor root;
    Anchor mount_ns{::open("/proc/self/ns/mnt", O_RDONLY | O_CLOEXEC)};
    Anchor cgroup_ns{::open("/proc/self/ns/cgroup", O_RDONLY | O_CLOEXEC)};
    void check_scope() const {
        if (Anchor(::open("/proc/self/ns/mnt", O_RDONLY | O_CLOEXEC)).identity !=
                mount_ns.identity ||
            Anchor(::open("/proc/self/ns/cgroup", O_RDONLY | O_CLOEXEC)).identity !=
                cgroup_ns.identity)
            fail("namespace", EXDEV);
    }
    explicit Scope(bool test) : fixture(test), root(open_root()) {
        struct statfs fs{};
        if (::fstatfs(root.fd.value, &fs))
            fail("statfs");
        if (!fixture && fs.f_type != CGROUP2_SUPER_MAGIC)
            fail("cgroup2", EINVAL);
    }

    int open_root() const { return ::open(fixture ? "fixture" : "/sys/fs/cgroup", directory); }

    Anchor validated_root() const {
        // Failure to establish shared scope invalidates every candidate.
        // The same errno on a leaf can instead be local to that candidate.
        try {
            check_scope();
            Anchor fresh(open_root());
            if (fresh.identity != root.identity)
                fail("root", EXDEV);
            return fresh;
        } catch (const std::system_error &error) {
            throw ScopeError(error);
        }
    }

    Anchor resolve(const std::string &name) const {
        auto fresh = validated_root();
        const bool systemd = name.starts_with("s:");
        Anchor parent(::openat(fresh.fd.value, systemd ? "system.slice" : "docker", directory));
        if (parent.identity.mount != root.identity.mount)
            fail("parent", EXDEV);
        const auto leaf = systemd ? "docker-" + name.substr(2) + ".scope" : name.substr(2);
        Anchor result(::openat(parent.fd.value, leaf.c_str(), directory));
        if (result.identity.mount != root.identity.mount)
            fail("leaf", EXDEV);
        return result;
    }
};

// Read bounded bytes only. No metric parsing or portable evidence output.
void collect(const Anchor &anchor) {
    constexpr std::array sources{
        "memory.current",   "memory.min",          "memory.low",       "memory.high",
        "memory.max",       "memory.peak",         "memory.events",    "memory.events.local",
        "memory.stat",      "memory.swap.current", "memory.swap.high", "memory.swap.max",
        "memory.swap.peak", "memory.swap.events",  "memory.pressure",  "memory.current"};
    for (const char *file : sources) {
        const std::string_view name{file};
        const int raw =
            ::openat(anchor.fd.value, file, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (raw < 0 && (errno == ENOENT || errno == EOPNOTSUPP) && name != "memory.current" &&
            name != "memory.max" && name != "memory.stat" && name != "memory.events")
            continue;
        Fd source(raw);
        if (key(raw).mount != anchor.identity.mount)
            fail("metric mount", EXDEV);
        std::array<char, 4096> buf;
        std::size_t total = 0;
        for (;;) {
            auto n = ::read(raw, buf.data(), buf.size());
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0)
                fail("read");
            if (!n)
                break;
            total += static_cast<std::size_t>(n);
            if (total > 16384)
                fail("size", EFBIG);
        }
    }
}

unsigned budget(std::size_t held) {
    struct rlimit bounds{};
    if (::getrlimit(RLIMIT_NOFILE, &bounds))
        return 0;
    std::error_code error;
    std::size_t count = 0;
    for (std::filesystem::directory_iterator it("/proc/self/fd", error);
         !error && it != std::filesystem::directory_iterator{}; it.increment(error))
        ++count;
    if (error || count <= held)
        return 0;
    // Exclude the enumeration FD. Reserve four temporary slots and eight spare.
    const auto other = count - 1 - held;
    if (bounds.rlim_cur == RLIM_INFINITY)
        return limit;
    if (bounds.rlim_cur <= other || bounds.rlim_cur - other <= 12)
        return 0;
    return static_cast<unsigned>(std::min<rlim_t>(limit, bounds.rlim_cur - other - 12));
}

struct ById {
    bool operator()(std::string_view a, std::string_view b) const {
        const auto order = a.substr(2).compare(b.substr(2));
        return order == 0 ? a < b : order < 0;
    }
};
using Candidates = std::map<std::string, unsigned, ById>;
class Session {
    Scope scope;
    std::map<std::string, Anchor, ById> cache;
    // Pending entries replace old ones in place. Never consult a pending
    // entry twice: the candidate map contains each key exactly once.
    unsigned previous{};

    std::string abort_batch(int code) {
        cache.clear();
        return "aborted" + std::to_string(code) + " held=0";
    }

  public:
    explicit Session(bool fixture) : scope(fixture) {}
    std::string scan(unsigned sequence, const Candidates &names, unsigned cap,
                     const std::string &mode) {
        if (!previous || sequence <= previous || sequence - previous != 1)
            cache.clear();
        previous = 0;
        std::erase_if(cache, [&](const auto &item) {
            auto pos = names.find(item.first);
            return pos == names.end() || pos->second != 1;
        });
        const auto capacity = std::min(cap, budget(cache.size()));
        while (cache.size() > capacity)
            cache.erase(std::prev(cache.end()));
        std::string report;
        for (const auto &[name, count] : names) {
            if (count != 1) {
                report += " Unknown:duplicate";
                continue;
            }
            try {
                auto current = scope.resolve(name);
                collect(current);
                if (mode == "pause") {
                    std::cout << "ready" << '\n' << std::flush;
                    std::string answer;
                    if (!std::getline(std::cin, answer) || answer != "resume")
                        throw std::runtime_error("interrupted");
                }
                if (scope.resolve(name).identity != current.identity)
                    fail("rebound", ESTALE);
                auto old = cache.find(name);
                std::string_view result = " Unknown:first";
                if (old != cache.end()) {
                    const auto prior = key(old->second.fd.value);
                    if (prior != old->second.identity)
                        result = " Unknown:metadata";
                    else if (prior != current.identity)
                        result = " Changed";
                    else
                        result = scope.fixture ? " Matched" : " Unknown:equal";
                    cache.erase(old);
                }
                report += result;
                if (cache.size() < capacity)
                    cache.emplace(name, std::move(current));
            } catch (const ScopeError &error) {
                return abort_batch(error.code().value());
            } catch (const std::system_error &error) {
                const int code = error.code().value();
                if (code == EXDEV || code == EMFILE || code == ENFILE)
                    return abort_batch(code);
                cache.erase(name);
                report += " Unknown:errno-" + std::to_string(code);
            }
        }
        if (mode == "abort") {
            cache.clear();
            return "aborted held=0";
        }
        previous = sequence;
        return report + " held=" + std::to_string(cache.size());
    }
};
} // namespace

int main(int argc, char **argv) try {
    const bool fixture = argc == 2 && std::string_view(argv[1]) == "--fixture";
    if (!fixture && (argc != 2 || std::string_view(argv[1]) != "--live"))
        return 2;
    Session session(fixture);
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::string mode, name;
        unsigned sequence{}, cap{}, repeats{};
        if (!(input >> mode >> sequence >> cap >> repeats) || !sequence || !repeats ||
            repeats > 10000 || (mode != "scan" && mode != "pause" && mode != "abort") ||
            (mode != "scan" && repeats != 1))
            return 2;
        Candidates names;
        unsigned entries = 0;
        while (input >> name) {
            if (++entries > limit || name.size() != 66 ||
                (!name.starts_with("s:") && !name.starts_with("d:")) ||
                name.find_first_not_of("0123456789abcdef", 2) != std::string::npos)
                return 2;
            ++names[name];
        }
        if (sequence > std::numeric_limits<unsigned>::max() - (repeats - 1) ||
            (mode == "pause" && entries != 1))
            return 2;
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        std::string output;
        for (unsigned i = 0; i < repeats; ++i) {
            auto observation = session.scan(sequence + i, names, cap, mode);
            if (i != 0 && observation != output)
                throw std::runtime_error("inconsistent benchmark batch");
            output = std::move(observation);
            if (output.starts_with("aborted"))
                break;
        }
        const auto ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        std::cout << ns << (output.starts_with("aborted") ? " " : "") << output << '\n'
                  << std::flush;
        if (!std::cout)
            return 1;
    }
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

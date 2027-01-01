// Standalone fixture only. Access the exact anonymous-namespace Session without
// exposing a test API or changing the probe's normal entry point.
#define main unused_probe_main
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "probe.cpp"
#undef main

#include <cstdlib>

extern "C" int real_openat(int, const char *, int, ...) asm("__real_openat");
extern "C" int wrap_openat(int, const char *, int, ...) asm("__wrap_openat");
extern "C" int real_close(int) asm("__real_close");
extern "C" int wrap_close(int) asm("__wrap_close");
extern "C" int real_statx(int, const char *, int, unsigned, struct statx *) asm("__real_statx");
extern "C" int wrap_statx(int, const char *, int, unsigned, struct statx *) asm("__wrap_statx");

namespace {
constexpr std::string_view first =
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr std::string_view second =
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
struct Acquisition {
    unsigned id;
    char leaf;
};
std::map<int, Acquisition> slots;
unsigned serial{};

void check(bool ok) {
    if (!ok)
        std::_Exit(91);
}

void record(const char *event, int fd) {
    const auto item = slots.at(fd);
    std::cerr << event << ' ' << fd << ' ' << item.id << ' ' << item.leaf << '\n';
}

void acquire(int fd, char leaf) {
    check(fd >= 3 && slots.emplace(fd, Acquisition{++serial, leaf}).second);
    record("open", fd);
}

void substitute(std::string_view action) {
    check(slots.size() == 2);
    const char target = action.front();
    const auto pos = std::find_if(slots.begin(), slots.end(), [target](const auto &entry) {
        return entry.second.leaf == target;
    });
    check(pos != slots.end());
    const int fd = pos->first;
    const auto path =
        std::filesystem::canonical("fixture/docker") / (target == 'a' ? first : second);
    check(std::filesystem::read_symlink("/proc/self/fd/" + std::to_string(fd)) == path);
    const bool same = action.substr(1) == ":same";
    const Fd source(::open(same ? path.c_str() : "other", directory));
    acquire(source.value, same ? target : 'x');
    // Keep the destination occupied. Its sole owner will close the replacement.
    check(::dup3(source.value, fd, O_CLOEXEC) == fd);
    record("displaced", fd);
    pos->second = slots.at(source.value);
    record("installed", fd);
}
} // namespace

int wrap_openat(int parent, const char *path, int flags, ...) {
    check(!(flags & O_CREAT) && (flags & O_TMPFILE) != O_TMPFILE);
    const int fd = real_openat(parent, path, flags);
    if (fd >= 0 && (path == first || path == second)) {
        check(flags == directory);
        acquire(fd, path[0]);
    }
    return fd;
}

int wrap_statx(int fd, const char *path, int flags, unsigned mask, struct statx *out) {
    const int result = real_statx(fd, path, flags, mask, out);
    if (slots.contains(fd)) {
        check(result == 0 && flags == AT_EMPTY_PATH && !*path);
        record("key", fd);
    }
    return result;
}

int wrap_close(int fd) {
    const int result = real_close(fd);
    if (slots.contains(fd)) {
        check(result == 0);
        record("close", fd);
        slots.erase(fd);
    }
    return result;
}

int main() try {
    const auto a = std::string("d:").append(first);
    const auto b = std::string("d:").append(second);
    const auto both = " " + a + " " + b;
    // The existing controller sends six requests and samples /proc after each.
    // Single-threaded fixture with an immutable process environment.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    const char *raw = std::getenv("MEMOPTIMA_STATX_FAULT");
    const std::string_view action = raw ? raw : "";
    check(action.empty() || action == "a:same" || action == "a:other" || action == "b:same" ||
          action == "b:other");
    Session session(true);
    for (unsigned seq = 1; seq <= 6; ++seq) {
        const bool active = seq >= 2 && seq <= 5;
        std::string line;
        check(static_cast<bool>(std::getline(std::cin, line)));
        check(line == "scan " + std::to_string(seq) + " 32 1" + (active ? both : ""));
        if (seq == 3 && !action.empty())
            substitute(action);
        std::cerr << "begin " << seq << '\n';
        const auto result =
            session.scan(seq, active ? Candidates{{a, 1}, {b, 1}} : Candidates{}, 32, "scan");
        std::cerr << "end " << seq << '\n';
        std::cout << '0' << result << '\n' << std::flush;
    }
    check(slots.empty());
    // Keep the session alive until the controller finishes its final descriptor count.
    check(std::cin.peek() == std::char_traits<char>::eof());
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

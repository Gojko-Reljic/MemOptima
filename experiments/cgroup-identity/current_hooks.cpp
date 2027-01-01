// Link only into the single-threaded disposable fixture probe.
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

extern "C" int real_openat(int, const char *, int, ...) asm("__real_openat");
extern "C" int wrap_openat(int, const char *, int, ...) asm("__wrap_openat");
extern "C" int real_close(int) asm("__real_close");
extern "C" int wrap_close(int) asm("__wrap_close");
extern "C" ssize_t real_read(int, void *, size_t) asm("__real_read");
extern "C" ssize_t wrap_read(int, void *, size_t) asm("__wrap_read");
extern "C" int real_statx(int, const char *, int, unsigned, struct statx *) asm("__real_statx");
extern "C" int wrap_statx(int, const char *, int, unsigned, struct statx *) asm("__wrap_statx");

namespace {
void check(bool ok) {
    if (!ok)
        std::_Exit(92);
}

auto target(int fd) { return std::filesystem::read_symlink("/proc/self/fd/" + std::to_string(fd)); }

char leaf(const std::filesystem::path &path) {
    const auto root = std::filesystem::current_path();
    if (path == root / "other")
        return 'x';
    for (char id : {'a', 'b'})
        if (path == root / "fixture/docker" / std::string(64, id))
            return id;
    return '-';
}

void replace(int fd, char id) {
    check(fd >= 3 && (id == 'a' || id == 'b') && leaf(target(fd)) == id);
    const int source = ::open("other", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    check(source >= 3 && source != fd && ::dup3(source, fd, O_CLOEXEC) == fd);
    check(real_close(source) == 0 && leaf(target(fd)) == 'x');
    check(std::fprintf(stderr, "swap %d %c\n", fd, id) > 0);
}

struct Metric {
    int fd = -1;
    int parent = -1;
    char delayed = '-';
    bool data = false;
    bool eof = false;
};
Metric metric;
unsigned current_calls{};
} // namespace

int wrap_openat(int parent, const char *path, int flags, ...) {
    check(!(flags & O_CREAT) && (flags & O_TMPFILE) != O_TMPFILE);
    const std::string_view name(path);
    if (!name.starts_with("memory."))
        return real_openat(parent, path, flags);
    check(metric.fd == -1 && leaf(target(parent)) != '-');
    if (name == "memory.current") {
        // Two current reads per candidate, A then B. Calls 5-8 belong to scan 3.
        ++current_calls;
        // The controller fixes the environment before launching the single thread.
        // NOLINTNEXTLINE(concurrency-mt-unsafe)
        const char *raw = std::getenv("MEMOPTIMA_STATX_FAULT");
        const std::string_view action = raw ? raw : "";
        if (current_calls == 5 && action == "a:before")
            replace(parent, 'a');
        if (current_calls == 7 && action == "b:before")
            replace(parent, 'b');
        if (current_calls == 6 && action == "a:after")
            metric.delayed = 'a';
        if (current_calls == 8 && action == "b:after")
            metric.delayed = 'b';
    }
    metric.parent = parent;
    metric.fd = real_openat(parent, path, flags);
    check(metric.fd >= 3);
    return metric.fd;
}

ssize_t wrap_read(int fd, void *buffer, size_t count) {
    const auto n = real_read(fd, buffer, count);
    if (fd != metric.fd || n < 0)
        return n;
    if (n == 0) {
        check(metric.data);
        metric.eof = true;
        return n;
    }
    const auto *bytes = static_cast<const char *>(buffer);
    check(!metric.data && n == 2 && bytes[1] == '\n');
    const auto file = target(fd);
    check(std::fprintf(stderr, "read %d %c %s %d\n", metric.parent, leaf(file.parent_path()),
                       file.filename().c_str(), static_cast<unsigned char>(bytes[0])) > 0);
    metric.data = true;
    return n;
}

int wrap_close(int fd) {
    const auto id = fd == metric.fd ? '-' : leaf(target(fd));
    const int result = real_close(fd);
    if (id != '-')
        check(result == 0 && std::fprintf(stderr, "close %d %c\n", fd, id) > 0);
    if (fd == metric.fd) {
        check(result == 0 && metric.eof);
        if (metric.delayed != '-')
            replace(metric.parent, metric.delayed);
        metric = Metric{};
    }
    return result;
}

int wrap_statx(int fd, const char *path, int flags, unsigned mask, struct statx *out) {
    const int result = real_statx(fd, path, flags, mask, out);
    if (result == 0 && fd != metric.fd) {
        const auto id = leaf(target(fd));
        if (id != '-')
            check(std::fprintf(stderr, "key %d %c\n", fd, id) > 0);
    }
    return result;
}

// Link into a separate fixture binary only. Trace the probe's statx calls on stderr.
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

extern "C" int real_statx(int, const char *, int, unsigned, struct statx *) asm("__real_statx");
extern "C" int wrap_statx(int, const char *, int, unsigned, struct statx *) asm("__wrap_statx");

namespace {
[[noreturn]] void stop() { std::_Exit(90); }

std::string target(int fd) {
    std::array<char, 4096> buf{};
    const auto link = "/proc/self/fd/" + std::to_string(fd);
    const auto n = ::readlink(link.c_str(), buf.data(), buf.size());
    if (n <= 0 || static_cast<std::size_t>(n) >= buf.size())
        stop();
    return {buf.data(), static_cast<std::size_t>(n)};
}

// Replace only the explicitly selected retained fixture descriptor. The probe
// still owns that number and closes the replacement through its normal path.
void replace(int fd, const std::string &path, bool same) {
    if (fd < 3 || (!path.ends_with("/fixture/docker/" + std::string(64, 'a')) &&
                   !path.ends_with("/fixture/docker/" + std::string(64, 'b'))))
        stop();
    const int other =
        ::open(same ? path.c_str() : ".", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (other < 0 || ::dup3(other, fd, O_CLOEXEC) != fd || ::close(other) != 0)
        stop();
}
} // namespace

extern "C" int wrap_statx(int fd, const char *path, int flags, unsigned mask, struct statx *out) {
    if (flags != AT_EMPTY_PATH || *path != '\0')
        stop();
    static unsigned calls = 0;
    // Single-threaded fixture process with a fixed environment.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    const auto *raw = std::getenv("MEMOPTIMA_STATX_FAULT");
    const std::string_view spec(raw ? raw : "");
    const auto prefix = std::to_string(++calls) + ":";
    const auto action = spec.starts_with(prefix) ? spec.substr(prefix.size()) : "pass";
    const auto name = target(fd);
    if (action == "reuse" || action == "reopen")
        replace(fd, name, action == "reopen");
    int result = real_statx(fd, path, flags, mask, out);
    if (result != 0 || (out->stx_mask & mask) != mask)
        stop();
    if (action == "lost") {
        // Model EBADF without leaving a stale owner that could close a recycled fd.
        result = -1;
        errno = EBADF;
    } else if (action == "ino") {
        out->stx_mask &= ~static_cast<unsigned>(STATX_INO);
    } else if (action == "mount") {
        out->stx_mask &= ~static_cast<unsigned>(STATX_MNT_ID);
    } else if (action == "denied" || action == "unsupported") {
        result = -1;
        errno = action == "denied" ? EACCES : ENOTSUP;
    } else if (action != "pass" && action != "reuse" && action != "reopen") {
        stop();
    }
    const int saved = errno;
    if (std::fprintf(stderr, "%u %d %s %d %u %s\n", calls, fd, std::string(action).c_str(),
                     result == 0 ? 0 : saved, result == 0 ? out->stx_mask : 0U, name.c_str()) < 0)
        stop();
    errno = saved;
    return result;
}

// Link only into the isolated experiment. The probe never requests file creation.
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sched.h>
#include <string_view>
#include <unistd.h>

extern "C" int real_openat(int, const char *, int, ...) asm("__real_openat");
extern "C" int wrapped_openat(int, const char *, int, ...) asm("__wrap_openat");
extern "C" int wrapped_openat(int fd, const char *path, int flags, ...) {
    if ((flags & O_CREAT) != 0 || (flags & O_TMPFILE) == O_TMPFILE) {
        errno = EINVAL;
        return -1;
    }
    static unsigned reads = 0;
    if (std::string_view(path) == "memory.stat" && ++reads == 4) {
        // The probe is single-threaded and its environment is fixed at launch.
        // NOLINTNEXTLINE(concurrency-mt-unsafe)
        const auto *value = std::getenv("MEMOPTIMA_BOUNDARY");
        const std::string_view action(value ? value : "");
        if (action == "enfile") {
            errno = ENFILE;
            return -1;
        }
        if (action == "mnt" || action == "cgroup") {
            if (::unshare(action == "mnt" ? CLONE_NEWNS : CLONE_NEWCGROUP) != 0) {
                std::perror("unshare");
                ::_exit(EXIT_FAILURE);
            }
        }
    }
    return real_openat(fd, path, flags);
}

// Access the unchanged probe's internal Anchor and key in a fixture-only binary.
#define main unused_probe_main
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "probe.cpp"
#undef main

#include <optional>

namespace {
void require(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}

std::size_t descriptors() {
    std::size_t count = 0;
    for ([[maybe_unused]] const auto &entry : std::filesystem::directory_iterator("/proc/self/fd"))
        ++count;
    require(count > 0, "missing enumeration descriptor");
    return count - 1;
}

void release(std::optional<Anchor> &owner) {
    if (!owner)
        throw std::runtime_error("missing owner");
    const int fd = owner.value().fd.value;
    owner.reset();
    require(::fcntl(fd, F_GETFD) == -1 && errno == EBADF, "slot still occupied");
}

void emit(const char *event, const Anchor &anchor) {
    const auto &k = anchor.identity;
    std::cout << event << ' ' << anchor.fd.value << ' ' << k.mount << ' ' << k.device << ' '
              << k.inode << '\n';
}

void create(int parent) {
    if (::mkdirat(parent, "leaf", 0700) != 0)
        fail("mkdirat");
}

void remove_leaf(int parent) {
    if (::unlinkat(parent, "leaf", AT_REMOVEDIR) != 0)
        fail("unlinkat");
    struct stat status{};
    require(::fstatat(parent, "leaf", &status, AT_SYMLINK_NOFOLLOW) == -1 && errno == ENOENT,
            "leaf still present");
}

void run(int parent, bool retain) {
    const auto baseline = descriptors();
    std::cout << "baseline " << baseline << '\n';
    create(parent);
    for (unsigned round = 0; round < 256; ++round) {
        std::optional<Anchor> prior(std::in_place, ::openat(parent, "leaf", directory));
        emit("prior", *prior);
        if (!retain) {
            release(prior);
            std::cout << "released\n";
        }
        require(descriptors() == baseline + (retain ? 1U : 0U), "unexpected reference count");
        remove_leaf(parent);
        std::cout << "absent\n";
        create(parent);
        std::optional<Anchor> current(std::in_place, ::openat(parent, "leaf", directory));
        emit("current", *current);
        if (retain) {
            require(key(prior->fd.value) == prior->identity, "unstable retained key");
            require(prior->fd.value != current->fd.value, "slot conflict");
            emit("rechecked", *prior);
            release(prior);
            std::cout << "released\n";
        }
        release(current);
        require(descriptors() == baseline, "descriptor leak");
        std::cout << "end " << round << '\n';
    }
    remove_leaf(parent);
}
} // namespace

int main(int argc, char **argv) try {
    require(argc == 2, "expected release or retain");
    const std::string_view mode(argv[1]);
    require(mode == "release" || mode == "retain", "unknown mode");
    // Never enter an existing tree. The controller supplies a private working directory.
    if (::mkdir("trial", 0700) != 0)
        fail("mkdir");
    const Fd parent(::open("trial", directory));
    run(parent.value, mode == "retain");
    std::cout.flush();
    return std::cout ? 0 : 1;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

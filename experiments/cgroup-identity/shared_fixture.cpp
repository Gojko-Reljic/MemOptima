// Access the unchanged internal Session only in this standalone fixture.
#define main unused_probe_main
// NOLINTNEXTLINE(bugprone-suspicious-include)
#include "probe.cpp"

#undef main

extern "C" int real_statx(int, const char *, int, unsigned, struct statx *) asm("__real_statx");
extern "C" int wrap_statx(int, const char *, int, unsigned, struct statx *) asm("__wrap_statx");

namespace {
constexpr std::array paths{"fixture", "/proc/self/ns/mnt", "/proc/self/ns/cgroup"};
std::array<int, 3> slots{};
std::array<unsigned, 3> fresh{};
unsigned captured{};
bool constructing{};
bool scanning{};

void require(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}

std::filesystem::path target(int fd) {
    return std::filesystem::read_symlink("/proc/self/fd/" + std::to_string(fd));
}

auto expected(std::size_t i) {
    return i == 0 ? std::filesystem::canonical(paths[0]) : std::filesystem::read_symlink(paths[i]);
}

void checkpoint(const std::string &message) {
    std::cout << message << '\n' << std::flush;
    std::string reply;
    require(std::getline(std::cin, reply) && reply == "next", "missing acknowledgement");
}

void substitute(std::size_t i, bool same) {
    const int fd = slots.at(i);
    require(fd >= 3 && target(fd) == expected(i), "unexpected destination");
    const auto original = key(fd);
    const Anchor source(
        ::open(same ? paths[i] : "other", same && i != 0 ? O_RDONLY | O_CLOEXEC : directory));
    require((source.identity == original) == same, "unexpected source key");
    require(source.fd.value != fd && ::dup3(source.fd.value, fd, O_CLOEXEC) == fd, "dup3 failed");
    require(key(fd) == source.identity, "replacement key mismatch");
}

void trial(unsigned start, std::string_view action) {
    captured = 0;
    constructing = true;
    Session session(true);
    constructing = false;
    require(captured == slots.size(), "incomplete capture");
    std::ostringstream header;
    header << "scope";
    for (std::size_t i = 0; i < slots.size(); ++i) {
        require(slots[i] >= 3 && target(slots[i]) == expected(i), "wrong shared slot");
        header << ' ' << slots[i];
    }
    checkpoint(header.str());
    const Candidates names{{"d:" + std::string(64, 'a'), 1}, {"d:" + std::string(64, 'b'), 1}};
    const unsigned end = start == 1 ? 4 : 6;
    for (unsigned seq = start; seq <= end; ++seq) {
        if (seq == 3 && action != "pass") {
            substitute(static_cast<std::size_t>(action.front() - '0'), action.substr(2) == "same");
            checkpoint("replaced");
        }
        fresh.fill(0);
        scanning = true;
        const auto result = session.scan(seq, names, 32, "scan");
        scanning = false;
        require(fresh == std::array<unsigned, 3>{4, 4, 4}, "unexpected fresh scope checks");
        checkpoint(std::to_string(seq) + result);
    }
}
} // namespace

int wrap_statx(int fd, const char *path, int flags, unsigned mask, struct statx *out) {
    const int result = real_statx(fd, path, flags, mask, out);
    if (result != 0)
        return result;
    if (constructing) {
        slots.at(captured++) = fd;
    } else if (scanning) {
        require(std::find(slots.begin(), slots.end(), fd) == slots.end(), "retained slot queried");
        const auto actual = target(fd);
        for (std::size_t i = 0; i < paths.size(); ++i)
            if (actual == expected(i))
                ++fresh[i];
    }
    return result;
}

int main(int argc, char **argv) try {
    require(argc == 2, "expected action");
    const std::string_view action(argv[1]);
    require(action == "pass" ||
                (action.size() > 2 && action[0] >= '0' && action[0] <= '2' && action[1] == ':' &&
                 (action.substr(2) == "same" || action.substr(2) == "other")),
            "invalid action");
    checkpoint("baseline");
    trial(1, action);
    checkpoint("released");
    trial(5, "pass");
    checkpoint("released");
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

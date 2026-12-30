# Cgroup identity boundary experiments

These results informed [ADR-100](../../DECISIONS.md#adr-100-defer-production-use-of-session-local-cgroup-identity-evidence)
under ADR-099. The probe from
aca521a remains unchanged. The linker hook belongs only in the fixture
binary. No experiment changes the build, public interfaces or evidence.

## Observations

One Fedora host ran Linux 7.3.11-200.fc44.x86_64 with unified cgroup v2.
The following results describe individual observations on that host.

| Experiment | Observation |
|---|---|
| Delegated cgroup churn | Each of four independent series replaced an empty leaf 256 times. Neither layout showed an adjacent or historical device/inode repeat within a series, with or without retaining the previous directory descriptor. |
| Deleted cgroups | In all 512 retained cases the old descriptor kept its original key and opening memory.current relative to it returned ENOENT after recreation. |
| Docker systemd layout | All five confirmed container restarts between scans returned Changed. A worker-only restart returned Unknown:equal, as did a stable live key. |
| Docker restart after collection and before revalidation | The candidate returned Unknown with ESTALE and retained no descriptor. The next two scans returned Unknown:first and Unknown:equal. |
| Fixture path restored before revalidation | Renaming A away, creating and moving B, then restoring A returned Matched. The endpoint comparison missed the transient substitution. |
| Bind mount over the same fixture leaf | A self-bind preserved the underlying inode but changed the mount. The scan aborted with EXDEV. After unmount, the next results were Unknown:first and Matched. |
| Mount and cgroup namespace switches, separately | Each real unshare during metric collection changed the corresponding namespace in procfs. Both the affected scan and a retry in the new context aborted with EXDEV. |
| Injected ENFILE | The whole scan aborted, including the first candidate. Both candidates started fresh on retry and matched on the following scan. |
| Process descriptor pressure | The original scale controls passed at one and zero available slots and recovered from real EMFILE. Descriptor counts went from 6 to 4,102 for 4,096 fixture directories and back to 6 after eviction. |

The hook intercepts the fourth memory.stat open in a fresh process, during
the second candidate of the second populated scan. All aborts reported an empty
cache. The runner verified a return to the baseline descriptor count
after injected ENFILE and the first abort for each namespace switch.
It did not count descriptors after the namespace retries or the bind
mount abort. Only the hook injected ENFILE. Host-wide exhaustion was not attempted.
Both GCC and Clang ASan/UBSan builds passed the instrumented controls.

## Interpretation for ADR-100

Keep equal live keys Unknown. The churn test bounds observations on one
kernel and cannot establish uniqueness. It uses real cgroups with synthetic
Docker names under a transient delegated service. Only the systemd layout
had live Docker coverage. The restoration case uses movable fixture
directories and does not establish that Docker performs that sequence.

Changed identifies a difference in observed keys within the checked scope.
Attributing that difference to a restart requires independent evidence.
Matched in these fixtures establishes endpoint equality only. A scope
change invalidates the session even when the path still resolves. A failed
scan must not provide a predecessor for a later comparison.

Before proposing production use, obtain cross-kernel guarantees, repeat
live tests on other hosts and the Docker directory layout, and measure
kernel memory and full scanner costs. Real system-wide exhaustion and
output failure at a session commit boundary remain unverified. These
results cannot set production descriptor budgets or repair prior artifacts.

## Reproduction

Run from the repository root as an unprivileged user. The boundary runner
requires user, mount and cgroup namespaces, procfs, and the
`unshare`, `mount` and `umount` commands.
It creates a private mount namespace before binding a temporary directory.
Churn requires a user systemd manager with DelegateSubgroup and delegated
memory control. The scale test needs space for 4,096 fixtures and
sufficient descriptor limits.

Run the live test on the host with access to a local rootful Docker daemon
through `/var/run/docker.sock`. It requires unified cgroup v2 with the
`systemd` cgroup driver and container scopes under `/system.slice`.
The test creates and removes four temporary containers using an existing
local Alpine image.

```sh
d=experiments/cgroup-identity
b=build/verify-136
mkdir -p "$b"
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror "$d/probe.cpp" -o "$b/probe"
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror "$d/probe.cpp" "$d/boundary_hooks.cpp" -Wl,--wrap=openat -o "$b/instrumented"
g++ -std=c++23 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "$d/probe.cpp" "$d/boundary_hooks.cpp" -Wl,--wrap=openat -o "$b/gcc-san"
clang++ -std=c++23 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "$d/probe.cpp" "$d/boundary_hooks.cpp" -Wl,--wrap=openat -o "$b/san"
python3 -B "$d/check_test.py"
python3 -B "$d/check.py" "$b/probe"
python3 -B "$d/check.py" "$b/probe" --scale
python3 -B "$d/boundary_checks.py" "$b/instrumented"
python3 -B "$d/boundary_checks.py" "$b/gcc-san"
python3 -B "$d/boundary_checks.py" "$b/san"
python3 -B "$d/churn.py"
python3 -B "$d/check.py" "$b/probe" --local-image alpine:3.24.4
```

# Cgroup directory identity probe

Manual Linux C++23 experiment for [ADR-099](../../DECISIONS.md#adr-099-define-session-local-evidence-of-cgroup-directory-identity)
on baseline `8fa2cb4`. This directory is outside the product build, installation
and default tests. The probe neither parses nor emits MemOptima artifacts.

See the [kernel identity analysis](KERNEL_IDENTITY.md) for the lifetime
argument, configuration limits and outstanding checks under ADR-100.

See the [Fedora live controls](FEDORA_CONTROLS.md) for the build-verified
Docker experiment and its separate reproduction commands.

The [qualification review](QUALIFICATION_REVIEW.md) maps the evidence to
ADR-101 and separates local failure checks from independent host validation.

The [two-candidate scope experiment](SCOPE_FAULTS.md) checks that a
shared failure discards all history while a local permission failure
preserves the other candidate.

The [descriptor ownership review](DESCRIPTOR_OWNERSHIP.md) traces anchor
lifetimes and proposes tests for slot replacement and reuse.

The [early replacement experiment](EARLY_REPLACEMENT.md) checks retained
leaf substitution before either current leaf opens.

The [last-reference experiment](LAST_REFERENCE.md) compares removal and
recreation with and without a retained leaf descriptor.

The [active descriptor experiment](CURRENT_SUBSTITUTION.md) checks which
metric bytes the probe reads when the current directory slot changes.

The [shared descriptor experiment](SHARED_OWNERSHIP.md) checks both
candidates after session anchor replacement and explicit session renewal.

The [eviction and abort controls](EVICTION_REUSE.md) check history and
ordinary slot reuse after candidate removal, capacity changes and abort.

The [combined ownership findings](OWNERSHIP_RESULTS.md) compare all five
experiments and identify the remaining decisions under ADR-101.

The [ownership boundary analysis](OWNERSHIP_BOUNDARIES.md) maps current
collection and session lifetimes to the remaining architecture questions.

## Run

Use an unprivileged user, Linux with statx mount IDs, procfs, Python 3.10+
and a C++23 compiler. Run from the repository root.

~~~sh
mkdir -p build/verify-135
d=build/verify-135
e=experiments/cgroup-identity
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror "$e/probe.cpp" -o "$d/probe"
python3 -B "$e/check_test.py"
python3 -B "$e/check.py" "$d/probe"
python3 -B "$e/check.py" "$d/probe" --scale
~~~

The controller sets a single 60-second deadline for each exchange, including
writes, the optional pause barrier, the Docker callback and the final reply.
A timeout kills and reaps the probe before container cleanup. Pause mode
accepts one entry only. Running as root skips the access-denial control
and prints a warning on stderr.

The scale test creates 4,096 temporary directories with four small files
each. It lowers and restores only the child process's soft descriptor limit.
The full 4,096-handle case needs at least 4,114 available descriptor numbers
with the six-descriptor baseline. Lower limits reduce admission.

For the optional live test use an isolated host configured as in the
[Docker experiment](../../docs/cgroup-instance-experiment.md). It requires
access to the local Docker socket and an existing trusted Alpine image.
Only the Python controller interacts with Docker. It creates four temporary
containers using the PR #133 helper, restarts one repeatedly and removes
the four on exit. Abrupt termination can leave containers behind.

~~~sh
python3 -B "$e/check.py" "$d/probe" --local-image alpine:3.24.4
~~~

For sanitizer checks rebuild with GCC and Clang using
`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` instead of
`-O2`. After each rebuild, run `python3 -B "$e/check.py" "$d/probe"` to
exercise the instrumented C++ probe. Run the scale measurements without
instrumentation.

## What the probe decides

One process represents one session. Input comes from the trusted test
controller. Each request supplies a sequence, retention cap, repeat count
and canonical Docker IDs with an explicit systemd or docker directory layout.
The session checks the root, mount IDs and namespace anchors at resolution.
It traverses components with O_RDONLY, O_DIRECTORY, O_NOFOLLOW and O_CLOEXEC.
All metric reads are relative to the same freshly opened leaf directory.
It reads the 15 schema-2 source names and repeats memory.current, limits
each file to 16 KiB, then independently resolves the path again. The
read anchor itself survives a successful admission. A recheck mismatch
invalidates the observation. It cannot seed a comparison.

| Observation | Result |
|---|---|
| First, absent predecessor or discontinuous sequence | Unknown |
| Same key on a live cgroup | Unknown (equal key, uniqueness unproven) |
| Same key in controlled fixtures with known stable identity | Matched |
| Different keys between valid adjacent observations in the same scope | Changed |
| Rebound during collection, duplicate or unreadable candidate | Unknown, no baseline |
| Scope mismatch, unverifiable shared root or namespace, or descriptor exhaustion during collection | Abort batch and clear history |

A live Changed result describes a directory change. Docker execution and
worker identity come independently from the controller. An equal key never
certifies live continuity in this experiment. Endpoint rechecks cannot
detect every intermediate A-B-A change. Fixture mode assumes the controller
owns the directory tree and knows the identity history.

The single-threaded cache retires absent or ambiguous keys and prefers
retained candidates in canonical ID and path order. Under pressure it
drops the last keys first. The ceiling is the smaller of 4,096, the
requested cap and remaining soft-limit space after subtracting other
open descriptors, four transient slots and eight spare slots. Four covers
the current read anchor plus a fresh root, parent and leaf during the
final recheck. Eight is an experimental margin. A failed budget query
disables retention. These values do not size the production scanner.

Only one generation is stored. Each unique candidate is handled once.
A completed batch advances the sequence. A simulated abort discards the
pending cache. End of input during the pause barrier exits the process.
There is no independent durable writer or output acknowledgment protocol.

## Observations

One host ran Linux 7.3.11-200.fc44.x86_64, Docker 29.10.2, cgroup v2 with
systemd, Alpine 3.24.4 and GCC 16.2.1. The final live run yielded:

- Stable execution and replacement of a child under the same PID 1 both
  yielded Unknown with equal directory keys.
- Five consecutive direct Docker restarts yielded five Changed results.
- A sixth restart after the reads and before revalidation yielded ESTALE
  from the probe's comparison and zero retained handles. The next accepted
  observation started fresh. The following comparison returned equal keys.

The following timings cover a full probe batch over the specified real
cgroups. Each cell summarizes 21 batch means of 100 scans after one warm-up
batch. P95 is the 20th ordered mean. The controller checks stable results
within each batch. Retention runs first. Zero retention still performs all
reads, scope checks, budget enumeration and final revalidation.

| Distinct cgroups | Retained | Median µs per scan | P95 µs per scan |
|---:|---:|---:|---:|
| 1 | 1 | 139.25 | 159.12 |
| 1 | 0 | 140.64 | 222.25 |
| 4 | 4 | 508.16 | 540.25 |
| 4 | 0 | 479.47 | 516.96 |

Open descriptors returned from seven and ten to six respectively. Times
include comparison and result construction but exclude candidate discovery,
Docker commands, input parsing, metric decoding, serialization and output.
They cannot predict end-to-end overhead or prove a speed advantage.

### Scale and failure controls

A separate run used ordinary directories with four required files and
missing optional sources. Values below are single warm observations, not
real cgroup timings. RSS includes allocator and input buffers.

| Directories | Open descriptors | Process RSS KiB | Scan ms |
|---:|---:|---:|---:|
| 0 | 6 | 4,152 | — |
| 64 | 70 | 4,200 | 8.29 |
| 512 | 518 | 4,432 | 36.62 |
| 4,096 | 4,102 | 6,236 | 277.70 |
| After eviction | 6 | 6,236 | — |

The controller also verified admission at one and zero slots, EMFILE
and recovery, both layouts, duplicates, ordering, eviction, sequence gaps,
abort, interruption, path replacement, root replacement, missing files,
access denial, symlinks, oversized reads and malformed input. GCC and
Clang sanitizer runs passed the fixture controls. Valgrind reported zero
errors and only inherited descriptors open at exit.

## Remaining questions

See [boundary experiments](BOUNDARIES.md) for follow-up measurements and limitations.

Collect kernel memory costs and full scanner timings across more hosts.
Test mount rebinding, namespace switches, inode reuse under churn, actual
ENFILE, and the live docker-directory layout. Establish which supported
kernels, if any, justify promoting equal keys to Matched. Validate output
failure handling against a real session commit boundary. Keep production
integration, artifact encoding and public report changes separate until
those decisions have explicit approval.

# Two-candidate scope failure experiment

[Qualification review](QUALIFICATION_REVIEW.md) follow-up at MemOptima
`98aa3e7`. This experiment characterizes the unchanged [probe](probe.cpp)
in fixture mode. It uses no Docker daemon or live cgroup. The results
do not qualify a live configuration or change production behavior.

**Finding.** In all 48 shared-scope cases the probe kept one anchor and
reported a fixture match for the other candidate despite losing the
ability to verify the shared root or namespace for one lookup. That
candidate matched again on the next scan. Under
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
loss of common scope must invalidate all affected links. This is a
reproduced discrepancy in the prototype. The fixture tree stayed stable,
so the experiment demonstrates an unsupported link, not an observed
collision or an incorrect production forecast.

## Method

The [runner](scope_checks.py) creates two distinct temporary docker-layout
directories A and B. Each trial starts a fresh process. Scan 1 measures
the empty baseline, scan 2 retains both anchors, scan 3 exercises one
fault, scans 4 and 5 check recovery and scan 6 removes both candidates.
The order remains A then B. Faulting A tests whether B crosses the gap.
Faulting B tests whether A's earlier result survives.

The uninstrumented binary and the [linker wrapper](scope_hooks.cpp)
without a fault must agree on every response and descriptor count.
The runner derives call numbers from that control trace, including
the read, final and prior leaf descriptors. It checks the prior number
against the previous read anchor. Each trial must hit exactly one
selected call with the expected number, descriptor, target and action.
The wrapper requires a successful underlying statx with both requested
bits. It either removes one returned bit or substitutes an error.
The runner verifies the resulting mask or errno.

The shared targets are the fresh root and the mount and cgroup namespace
handles read during resolution. These injections affect statx on an
already open descriptor. They do not deny the preceding namespace open
or actually switch namespaces. Separate [namespace controls](BOUNDARIES.md)
exercise real switches. Two additional trials use chmod on one temporary
leaf with the unmodified binary. No host cgroup permissions change.

## Recorded outcomes

| Target | Cases per build | Result on scan 3 | Recovery |
|---|---:|---|---|
| Shared root or either namespace, initial and final resolution | 48 | One Unknown and one Matched, one retained | Other candidate still Matched on scan 4 |
| Current leaf, initial and final resolution | 16 | One Unknown and one Matched, one retained | Affected candidate starts fresh on scan 4 |
| Retained predecessor metadata | 8 | One Unknown and one Matched, one retained | Current anchor also discarded for affected key |
| Simulated EBADF on predecessor | 2 | Unknown for affected key, one retained | Affected candidate starts fresh |
| Descriptor replaced with another directory | 2 | Unknown:metadata for affected key, both current anchors retained | Both match on scan 4 |
| Descriptor replaced with a fresh open of the same leaf | 2 | Both Matched, both retained | Both match on scan 4 |
| Real permission loss on one leaf, outside the 78 hook cases | 2 | EACCES for affected key, one retained | Restore permission before scan 4, affected key starts fresh |

The first three rows each use four faults per site and candidate.
Missing STATX_INO or STATX_MNT_ID on success both produced ENOTSUP.
Direct EACCES and ENOTSUP produced their respective errors. After a
prior-key read failure, discarding the independently valid current
anchor sacrifices a potential next comparison but avoids a false link.
All trials returned two fixture matches by scan 5.

For example, omitting STATX_MNT_ID on B's final root lookup produced
the following sequence on this host. Counts exclude the controller.

| Scan | A | B | Held | Open descriptors |
|---|---|---|---:|---:|
| 1 | absent | absent | 0 | 6 |
| 2 | Unknown:first | Unknown:first | 2 | 8 |
| 3 | Matched | Unknown:errno-95 | 1 | 7 |
| 4 | Matched | Unknown:first | 2 | 8 |
| 5 | Matched | Matched | 2 | 8 |
| 6 | absent | absent | 0 | 6 |

The runner checks actual counts against the measured baseline plus
reported retention after each response. It found no excess descriptors.
A retained link can still be semantically invalid even when its
descriptor is correctly accounted for.

## Descriptor ownership

The wrapper simulates EBADF to avoid an outstanding owner closing a
recycled descriptor later. For the two replacement variants, dup3
actually replaces the selected fixture descriptor after opening another
directory or the same path. The probe owns the replacement number and
closes it normally. The different-directory case checks metadata drift.
The same-path case shows that metadata equality does not prove custody
of the original open file description. The directory remained present
and the current anchor was already open. This does not simulate inode
reuse after all references disappear. Neither result authorizes a live
match. Continuous ownership must be established separately.

## Reproduction

Run in Bash from the repository root as an unprivileged user without
permission bypass capabilities. Use Linux with procfs, statx mount IDs,
Python 3.10+, and a linker supporting `--wrap`. The comparison requires
both GCC (`g++`) and Clang (`clang++`) with C++23, ASan and UBSan support.
Use a temporary filesystem that enforces directory permissions. Keep
the instrumented executable restricted to these fixtures.

```bash
set -euo pipefail
d=experiments/cgroup-identity
b=build/verify-143
mkdir -p "$b"
for compiler in g++ clang++; do
    flags=(-std=c++23 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
    "$compiler" "${flags[@]}" "$d/probe.cpp" -o "$b/$compiler-plain"
    "$compiler" "${flags[@]}" "$d/probe.cpp" "$d/scope_hooks.cpp" -Wl,--wrap=statx -o "$b/$compiler-hooked"
    python3 -B "$d/scope_checks.py" "$b/$compiler-plain" "$b/$compiler-hooked" > "$b/$compiler.log"
    tail -1 "$b/$compiler.log"
done
cmp "$b/g++.log" "$b/clang++.log"
```

GCC at -O2 and both sanitizer builds produced byte-identical result
logs on this host. Call numbers and baseline counts can vary between
environments. A successful run confirms reproduction of the recorded
behavior, including the gap. These expectations are specific to the
baseline and must be revisited for a corrected prototype.

## Proposed follow-up

In a separately approved prototype change, distinguish failures of
shared scope from candidate-local errors by operation. Clearing history
for every EACCES or ENOTSUP would unnecessarily discard unrelated valid
leaves. On shared uncertainty, discard pending results and anchors for
the affected scope and prevent links across that scan. Verify a return
to the empty baseline and two fresh starts on recovery. Preserve the
local permission control. Keep descriptor ownership checks separate
from key comparisons. The independent host and production integration
requirements in ADR-100 and ADR-101 remain open.

# Replacing retained session scope descriptors

Fourth [ownership experiment](DESCRIPTOR_OWNERSHIP.md) at `86f4ff3`.
Both candidates continued to report fixture `Matched` on two scans
after substitution of any one session anchor. Even an unrelated
directory in a namespace slot produced no warning while fresh lookups
remained unchanged. A new Session started both candidates from scratch.

## Setup and evidence

The [driver](shared_fixture.cpp) includes the unchanged probe with its
entry point renamed. A linker wrapper captures the three descriptors
queried through statx during Session construction. The driver verifies
their targets in order against the fixture root, mount namespace and
cgroup namespace. All experiments use a disposable directory and the
process's own namespace handles. There is no namespace switch.

The [controller](shared_checks.py) first checks the plain fixture probe
on two stable Docker-layout leaves A and B. It runs a pass-through driver
and six substitution trials in separate processes. Within each trial
the driver constructs two sessions in sequence in the same process.

1. Establish both baselines on scan 1 and compare on scan 2.
2. Before scan 3, open the selected target again or open a separate
   directory. Require the expected key equality or difference. Replace
   only the captured slot via dup3, verify the installed key and release
   the source. Keep all paths and both namespace memberships unchanged.
3. Observe scans 3 and 4 without restoring the slot. Destroy the session
   with both candidates still retained.
4. Construct a new session and continue with sequences 5 and 6. This
   avoids manufacturing a sequence gap to force a history reset.
   Destroy the second session and check cleanup again.

At each handshake the controller inspects the child's descriptor table
and both namespace links via procfs. It checks all shared slot numbers
and targets, baseline entries and retained leaf paths. Immediately after
substitution it expects the same table except for the selected target
in the different-directory case. In the same-target case the link text
cannot distinguish the two opens. Evidence of substitution comes from
the successful dup3 with a distinct fresh source descriptor.

During each scan the wrapper counted four successful fresh statx queries
per shared target, consistent with two resolutions for each of A and B.
None used the captured slots. The driver's explicit substitution checks
occur outside this count.

## Results

Each row describes both candidates. The action numbers in the runner
denote 0 for root, 1 for mount namespace and 2 for cgroup namespace.

| Retained slot | Replacement | Scans 3 and 4 | New session scan 5 | Scan 6 |
|---|---|---|---|---|
| None | Pass-through | Matched | Unknown:first | Matched |
| Root | Same target | Matched | Unknown:first | Matched |
| Root | Other directory | Matched | Unknown:first | Matched |
| Mount namespace | Same target | Matched | Unknown:first | Matched |
| Mount namespace | Other directory | Matched | Unknown:first | Matched |
| Cgroup namespace | Same target | Matched | Unknown:first | Matched |
| Cgroup namespace | Other directory | Matched | Unknown:first | Matched |

All seven trials passed in each of four builds. At the checkpoints
the child had three descriptors before construction, six with just
the session anchors and eight with both leaves. Both session destructions
returned to the original three entries in all 28 runs. These are
checkpoint counts, excluding transient opens between observations.
The four summary logs agreed byte for byte on this host.

## Interpretation

The [shared failure regression](SCOPE_FAULTS.md) covers detected failures
of fresh resolution. Here fresh lookups still agree with the stored
identities. The probe never reaches that abort path. Unlike the
[active leaf experiment](CURRENT_SUBSTITUTION.md), the next scan does
not query the displaced slot as a predecessor. The fixture therefore
keeps history for both candidates across the injected loss of custody.

Under [ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
unverifiable common scope cannot support either verified link. The
new-session control demonstrates fresh baselines after explicit teardown.
It does not demonstrate automatic detection or recovery. These deliberate
in-process substitutions establish a limitation of the experimental
probe. They do not establish spontaneous loss, incorrect production
output or a qualified live configuration. Live equality remains Unknown.

## Reproduction

Run in Bash from the repository root with Linux procfs access to the
child descriptors and namespace links, statx mount IDs, Python 3.10+,
C++23, sanitizer runtimes and a linker supporting --wrap. Use the
standalone driver only through the temporary fixture controller.

~~~bash
set -e
b=build/verify-149
d=experiments/cgroup-identity
mkdir -p "$b"
for c in g++ clang++; do
 for v in opt san; do
  flags=(-std=c++23 -Wall -Wextra -Werror -O2)
  if [[ $v == san ]]; then flags+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all); fi
  p=$b/$c-$v
  "$c" "${flags[@]}" "$d/probe.cpp" -o "$p"
  "$c" "${flags[@]}" "$d/shared_fixture.cpp" -Wl,--wrap=statx -o "$p-hooked"
 done
done
for p in "$b"/{g++,clang++}-{opt,san}; do
 python3 -B "$d/shared_checks.py" "$p" "$p-hooked" > "$p.log"
 echo "$p"
 cmp "$b/g++-opt.log" "$p.log"
done
cat "$b/g++-opt.log"
~~~

# Replacing a retained leaf between scans

First fixture experiment from the [ownership review](DESCRIPTOR_OWNERSHIP.md)
at `6dcc7d2`. A fresh open of the same stable leaf replaced the previous
read description before the next scan. The fixture still reported
`Matched`. The original owner no longer held its original description,
so this result cannot establish the pair evidence required by
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches).
Live equality remains Unknown.

## Method

The [fixture driver](ownership_fixture.cpp) includes the unchanged probe
with its entry point renamed, solely to call the internal Session in one
translation unit. It accepts six fixed requests in a temporary tree.
The [controller](ownership_checks.py) compares the uninstrumented probe
and pass-through driver on every response and descriptor count, ignoring
timing. It runs each substitution in a separate process.

Scan 1 measures the empty baseline. Scan 2 retains A and B. After the
controller samples the process and sends request 3, the driver checks
the target slot against its expected fixture path via procfs. It opens
the same leaf or a separate directory X and uses dup3 to replace the
occupied slot. It closes the source before entering scan 3. Scans 4
and 5 check recovery and scan 6 removes both candidates.

Linker wrappers trace successful leaf opens, key queries and closes.
The driver also records the extra open and both sides of the successful
dup3 operation. Each fresh open gets a new acquisition ID. The installed
reference shares the source ID. The Python checker reconstructs slot
lifetimes independently of the reported relations. It requires the
expected sequence including temporary final lookups, prior queries,
release of each predecessor and an empty ledger at the end. This is
instrumentation of selected calls in one process, not a kernel-wide audit.

For example, the A same-path run recorded slot 8 with ID 1 after scan 2.
The new open received ID 5 in slot 6. ID 5 replaced ID 1 in slot 8,
then slot 6 closed. Scan 3 opened A with ID 6 in slot 10 and queried
ID 5 as the predecessor. No extra reference was held for tracing.

## Results

| Before scan 3 | A on scan 3 | B on scan 3 |
|---|---|---|
| Pass-through | Matched | Matched |
| Reopen A | Matched | Matched |
| Replace A with X | Unknown:metadata | Matched |
| Reopen B | Matched | Matched |
| Replace B with X | Matched | Unknown:metadata |

Both candidates started with Unknown:first on scan 2. Both current
anchors were retained on scan 3 and both candidates matched on scans
4 and 5. The six measured descriptor counts were 6, 8, 8, 8, 8 and 6
in every trial. No excess descriptors remained at the final checkpoint.
All four builds produced byte-identical logs here. Slot numbers and
baseline counts can vary across environments.

Unlike the [late substitutions](SCOPE_FAULTS.md#descriptor-ownership),
both early cases replace the predecessor before either current leaf
opens. The same-path case opens the replacement before displacing the
old reference. The directory remains present throughout. This breaks
custody of the original description without demonstrating a gap in
directory references or inode reuse. The different-directory case
detects key drift. Neither case demonstrates a collision or a live
misclassification. Last-reference release and recreation, current-slot
substitution, shared-anchor substitution and normal eviction controls
remain separate experiments.

## Reproduction

Run from the repository root on Linux with procfs, statx mount IDs,
Python 3.10+, C++23, sanitizer runtimes and a linker supporting --wrap.
Use the driver only through the temporary fixture controller.

~~~bash
set -euo pipefail
cd experiments/cgroup-identity
b=../../build/verify-146
mkdir -p "$b"
for c in g++ clang++; do
 for v in opt san; do
 flags=(-std=c++23 -Wall -Wextra -Werror -O2)
 if [[ $v == san ]]; then flags+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all); fi
 p=$b/$c-$v
 "$c" "${flags[@]}" probe.cpp -o "$p"
 "$c" "${flags[@]}" ownership_fixture.cpp -Wl,--wrap=openat,--wrap=statx,--wrap=close -o "$p-hooked"
 python3 -B ownership_checks.py "$p" "$p-hooked" > "$p.log"
 grep "fds " "$p.log"
 cmp "$b/g++-opt.log" "$p.log"
 done
done
~~~

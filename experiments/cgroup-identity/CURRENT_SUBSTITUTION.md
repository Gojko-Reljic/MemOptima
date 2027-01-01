# Substituting the active directory during collection

Third [ownership experiment](DESCRIPTOR_OWNERSHIP.md) at `66a4179`.
Replacing the current read descriptor before collection redirected
all 16 reads for one candidate to another directory. Replacing it
after collection redirected none. Both trials produced a fixture
`Matched` on that scan. The next scan detected the stale association.

## Method

The [controller](current_checks.py) creates two Docker-layout leaves A
and B and a distinct directory X on the same mount. Each contains the
15 metric files requested by the [unchanged probe](probe.cpp). Each
file contains a unique marker byte followed by a newline. These markers
test byte provenance only. The probe does not parse metric values.

The [linker wrappers](current_hooks.cpp) run in a separate fixture
binary. The controller reuses the [six-scan runner](scope_checks.py).
It compares all verdicts and descriptor counts for a plain process and
a pass-through process. Each injection uses a fresh process. Scan 1
measures the baseline and scan 2 retains both candidates. On scan 3
the wrapper verifies the selected directory through procfs and uses
dup3 to place a fresh open of X in the current slot, then closes the
temporary source. Neither original path changes.

- Before collection, substitute immediately before opening the first
  memory.current relative to the selected anchor.
- After collection, substitute after EOF and successful close of the
  second memory.current, before final resolution.

The wrapper counts memory.current opens in A then B order. The checker
requires exactly one swap at the selected point in the full trace.
For every read it compares the actual metric descriptor path from
procfs, the file name and the byte returned by read against the expected
source. It also checks the initial and final directory key queries,
the prior slot queried on the next scan and the closing of leaf slots.
For example, the early A trial used slot 10. Its first read came from
X/memory.current with byte 63. A/memory.current would have yielded 33.

## Results

| Scan 3 action | Sources for A and B on scan 3 | Scan 3 verdicts | Scan 4 verdicts |
|---|---|---|---|
| Pass-through | A, B | Matched, Matched | Matched, Matched |
| Before A | X, B | Matched, Matched | Unknown:metadata, Matched |
| Before B | A, X | Matched, Matched | Matched, Unknown:metadata |
| After A | A, B | Matched, Matched | Unknown:metadata, Matched |
| After B | A, B | Matched, Matched | Matched, Unknown:metadata |

Each source in the table covers all 16 reads, including memory.current
twice. Scans 4 and 5 read from A and B. On scan 4 the prior slot for
the affected candidate still pointed to X. The probe closed that slot
and retained the new valid anchor. Both candidates matched on scan 5.
Scan 6 removed both. Descriptor counts were 6, 8, 8, 8, 8 and 6 in
every trial. GCC and Clang optimized and ASan/UBSan builds produced
byte-identical traces on this host. Slot numbers and counts can vary.

## Interpretation under ADR-101

The initial key is captured before substitution. Collection checks
the metric mount, which X shares. Final resolution finds the original
directory and compares it with the stored key. That comparison never
queries the substituted current slot. The prior check on scan 3 still
uses the valid predecessor from scan 2. The mismatch becomes visible
only when the substituted slot itself serves as predecessor on scan 4.

Under [ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
the affected observation lacks continuous ownership in both cases.
It cannot support a verified link or a successor baseline. A later
warning cannot validate earlier reads. The fixture verdicts document
the current limitation. The test deliberately breaks ownership within
the process and does not establish a spontaneous race, a production
misattribution or a live match. Equal live keys remain Unknown.

## Reproduction

Run in Bash from the repository root on Linux with procfs, statx mount
IDs, Python 3.10+, C++23, sanitizer runtimes and linker --wrap support.
Use the instrumented binary only with the temporary fixture controller.

~~~bash
set -e
b=build/verify-148
d=experiments/cgroup-identity
mkdir -p "$b"
for c in g++ clang++; do
 for v in opt san; do
  flags=(-std=c++23 -Wall -Wextra -Werror -O2)
  if [[ $v == san ]]; then flags+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all); fi
  p=$b/$c-$v
  "$c" "${flags[@]}" -c "$d/probe.cpp" -o "$p.o"
  "$c" "${flags[@]}" "$p.o" -o "$p"
  "$c" "${flags[@]}" "$p.o" "$d/current_hooks.cpp" -Wl,--wrap=openat,--wrap=read,--wrap=close,--wrap=statx -o "$p-hooked"
 done
done
for p in "$b"/{g++,clang++}-{opt,san}; do
 python3 -B "$d/current_checks.py" "$p" "$p-hooked" > "$p.log"
 echo "$p"
 grep "fds " "$p.log"
 cmp "$b/g++-opt.log" "$p.log"
done
~~~

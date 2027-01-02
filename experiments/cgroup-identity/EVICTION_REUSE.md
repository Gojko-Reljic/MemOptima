# Ordinary slot reuse after eviction and abort

The fifth [ownership experiment](DESCRIPTOR_OWNERSHIP.md) at `1dcede3`
checks whether the fixture carries a previous comparison across eviction
or an aborted batch. No descriptor is forcibly closed or replaced.
The probe owns all references throughout each trial.

## Controls

The [controller](eviction_checks.py) runs each case in a fresh process
with two stable temporary leaves A and B. It tests the plain probe and
the same probe object linked with the existing [wrappers](current_hooks.cpp)
in pass-through mode. The controller clears the injection selector.
It checks each response against the expected verdicts and inspects the
child's descriptor table via procfs after every response. Counts must
agree across builds of the plain and traced pair. Slot numbers are
recorded independently and may vary.

The traced run additionally checks leaf key queries, all 16 marked reads,
final resolution, eligible prior comparisons and successful leaf closes.
Evicted predecessors must close before collection. An uncached current
leaf closes at the end of its candidate. The explicit abort mode instead
processes both candidates before discarding the pending report and
closing both pending leaves. It models a batch abort, not process death.

Scan 1 establishes the empty session baseline. Scans 2 and 3 establish
two first observations and two matches. Only scan 4 varies. Scan 5
restores both candidates and capacity two, scan 6 confirms recovery
and scan 7 removes both. Sequence numbers remain consecutive.

## Results

Entries show A then B. First means Unknown:first. A dash means absent.

| Scan 4 case | Scan 4 result | Held | Scan 5 result |
|---|---|---:|---|
| Uninterrupted | Matched, Matched | 2 | Matched, Matched |
| Omit A | —, Matched | 1 | First, Matched |
| Omit B | Matched, — | 1 | Matched, First |
| Capacity one | Matched, First | 1 | Matched, First |
| Capacity zero | First, First | 0 | First, First |
| Abort | aborted | 0 | First, First |

With capacity one, B held slot 8 on scan 3. A held slot 8 on scan 4
and B again held slot 8 on scan 5. B had no eligible predecessor on
either scan 4 or scan 5. After abort, scan 4 returned to the six
baseline descriptors and scan 5 reused B's former slot 8 for A.
Both candidates matched on scan 6 in every case. Scan 7 restored the
original descriptor table in all 48 processes (six cases, two binaries,
four build configurations). The four summary logs agreed byte for byte
on this host.

No comparison crossed an eviction or aborted batch in these trials.
The checker does not require the allocator to repeat any slot number.
These fixture results cover normal cleanup, leaving the limitations of
[active substitution](CURRENT_SUBSTITUTION.md) and
[shared substitution](SHARED_OWNERSHIP.md) open. They do not qualify
live matches under [ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches).

## Reproduction

Run in Bash from the repository root with Linux procfs access to the
child's descriptors, statx mount IDs, Python 3.10+, C++23, sanitizer
runtimes and linker --wrap support. Use the traced binary only in
temporary fixtures. Compare verdicts if local slot allocations differ.

~~~bash
set -e
b=build/verify-150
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
 python3 -B "$d/eviction_checks.py" "$p" "$p-hooked" > "$p.log"
 echo "$p"
 cmp "$b/g++-opt.log" "$p.log"
done
cat "$b/g++-opt.log"
~~~

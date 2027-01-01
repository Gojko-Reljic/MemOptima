# Last owned reference and directory recreation

This second [ownership experiment](DESCRIPTOR_OWNERSHIP.md) follows
[early replacement](EARLY_REPLACEMENT.md) at `3eae269`. The earlier
same-path substitution opened a new description before displacing the
old one. Here the release arm closes the only leaf descriptor owned by
the fixture before removing the directory. The control keeps that
descriptor open until the replacement has been opened and checked.

## Method

The standalone [driver](recreation_fixture.cpp) includes the unchanged
probe with a renamed entry point to reuse its directory flags, Anchor
and statx key. It bypasses Session and the candidate cache. The
[controller](recreation_checks.py) creates a private temporary directory
per process. The driver requires a fresh trial directory and holds that
directory open for relative operations on one empty leaf. No observer
opens the leaf to record its lifetime.

Each arm runs 256 rounds. Each round opens the existing leaf and records
its descriptor number and key (mount ID, device, inode).

1. In release mode, reset the owning object and immediately require
   F_GETFD to fail with EBADF. In retain mode, keep that object alive.
   Count descriptors via procfs, excluding the enumeration descriptor.
   Require the empty baseline or exactly one additional slot, respectively.
2. Remove the leaf with unlinkat and AT_REMOVEDIR. Require a no-follow
   lookup to fail with ENOENT. Require a successful mkdirat at the same
   name, then open the new directory and record its slot and key.
3. In retain mode, require distinct slots and recheck the original key
   through the old descriptor while both are open. Release the old owner.
4. Release the new owner, check the baseline count and leave the new
   directory in place for the next round. Remove the last leaf on exit.

The controller checks event order, stable mount and device, continuity
of the recreated key into the next round, and empty final contents.
It counts descriptor number reuse separately from adjacent key equality.
An adjacent equal key after release is recorded as reuse. Under valid
overlap it fails the trial for investigation. A key seen only in an
older generation is counted separately because those references were
already released. History is local to one process and arm.

## Observations

GCC 16.2.1 and Clang 22.1.8 each ran optimized and ASan/UBSan builds
on tmpfs and Btrfs on one host. Each row aggregates four builds.

| Filesystem | Arm | Rounds | Same slot | Adjacent equal key | Older key reused |
|---|---|---:|---:|---:|---:|
| tmpfs | Release | 1,024 | 1,024 | 0 | 0 |
| tmpfs | Retain | 1,024 | 0 | 0 | 0 |
| Btrfs | Release | 1,024 | 1,024 | 0 | 0 |
| Btrfs | Retain | 1,024 | 0 | 0 | 0 |

All 4,096 rounds returned to four descriptors including the parent.
All retained keys survived the recheck. Neither allocator had to reuse
an inode for the test to pass. Five [synthetic tests](recreation_checks_test.py)
cover adjacent reuse after release, equal keys under overlap, older
reuse, reversed release ordering and a changed prior key.

## Limits

The slot number alone would have linked every released pair despite
confirmed removal and recreation. Absence of observed inode reuse gives
no bound on future reuse. The test controls its own references only.
It cannot establish when kernel objects are freed or exclude external
references. The traces are driver observations, not a system-wide audit.
These are ordinary filesystems on one host. No cgroup2, Docker, namespace
transition or live match was tested. The configuration requirements of
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
remain open and equal live keys remain Unknown.

## Reproduction

Run in Bash from the repository root on Linux with procfs, statx mount
IDs, Python 3.10+, C++23 and sanitizer runtimes. Check the actual mounts
first. Adjust the two writable parent paths to compare different local
filesystems. The specific counts and allocation patterns can vary.

~~~bash
set -euo pipefail
b=$PWD/build/verify-147
d=experiments/cgroup-identity
mkdir -p "$b"
for c in g++ clang++; do
 for v in opt san; do
  flags=(-std=c++23 -Wall -Wextra -Werror -O2)
  if [[ $v == san ]]; then flags+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all); fi
  "$c" "${flags[@]}" "$d/recreation_fixture.cpp" -o "$b/$c-$v"
 done
done
df -T /tmp "$b"
python3 -B "$d/recreation_checks_test.py"
for c in g++ clang++; do
 for v in opt san; do
  for parent in /tmp "$b"; do
   echo "$c $v $parent"
   python3 -B "$d/recreation_checks.py" "$b/$c-$v" "$parent"
  done
 done
done
~~~

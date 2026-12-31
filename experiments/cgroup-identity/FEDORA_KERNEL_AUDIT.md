# Fedora 44 cgroup directory identity audit

This source review applies [ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
at MemOptima `ed60070`. It covers one native x86-64 build. The matching
Fedora sources support the three premises in the [upstream review](KERNEL_IDENTITY.md)
for overlapping directory references in one validated kernfs root.
**Live equality remains Unknown.** The review narrows the source evidence
gap. It does not qualify a host or enable a production comparison.

## Connecting the running kernel to the source

| Observation | Result |
|---|---|
| Running release | `7.3.11-200.fc44.x86_64` |
| GNU build ID | `75be87450e5360c6bd872c6ce335b466ca83f591` in the running kernel notes and the ELF extracted from the boot image |
| Boot image SHA-256 | `82a90f0b98f4dd708d1d0e5334660f5445b9b5c2a21c086bea7d091e2cd634bc` |
| Installed configuration SHA-256 | `30627048cd3528399264c7fb08980465d68fc73b321c9f691db4d7f22f512198` |
| Source recorded by both kernel-core and kernel-devel | `kernel-7.3.11-200.fc44.src.rpm` |
| Host view | cgroup2 at `/sys/fs/cgroup`, filesystem root `/`, local Docker reporting cgroup v2 and the systemd driver |

The boot image and configuration hashes matched the corresponding
`/lib/modules` file digests recorded by kernel-core. The boot configuration
also matched the kernel-devel `.config`. The installed configuration enables
64BIT, X86_64, KERNFS, CGROUPS, MEMCG, NAMESPACES and IA32_EMULATION.
The last option supplies no evidence for a compat process. No active
entries were visible in `/sys/kernel/livepatch` at inspection time.

### Distribution inputs

The [Koji source RPM](https://kojipkgs.fedoraproject.org/packages/kernel/7.3.11/200.fc44/src/kernel-7.3.11-200.fc44.src.rpm)
had SHA-256 `f6cdf45a2625453fd82ecaf552894de71b96363f43f9d93e46db504328543bb8`.
The [signed copy](https://kojipkgs.fedoraproject.org/packages/kernel/7.3.11/200.fc44/data/signed/6d9f90a6/src/kernel-7.3.11-200.fc44.src.rpm)
had SHA-256 `bc3fef675edc836fa914a0914cb70494219d780f86b2d425a3fd85ff299c09d6`.
RPM verified the header signature against the installed Fedora 44 key
`36f612dcf27f7d1a48a835e4dbfcf71c6d9f90a6` and both SHA-256 digests.
The source tarball, spec and both patches extracted from the two packages
compared byte for byte equal.

| File | SHA-256 |
|---|---|
| linux-7.3.11.tar.xz | `b2679f25dbeaf5ddfd81a7d391ad8a5f40472d8291b5d9e261e9218c7b5ebb23` |
| kernel.spec | `d57cb205539388372f1463a91fdd03c00c00e65754ae5d2f92a766f74f7ea4e8` |
| patch-7.3-redhat.patch | `0b7a52729acd777dcbf6d7509aa61efefd2c10da21916cd32d6961da4eb03e39` |

The spec defaults to distribution patches and guards the Red Hat patch
with `nopatches`. Its preparation section (2097–2109) then considers
`linux-kernel-test.patch`, which is empty. The Red Hat patch has 81
Git diff headers. No target directly modifies the files traced below.
This check concerns direct edits only. It does not exclude indirect
effects of other changes, build options or instrumentation. The extracted
`include/linux/kernfs.h` also matched the installed development header
byte for byte. The audit did not execute the spec or rebuild the kernel.

## Source trace

Locations below refer to the packaged Linux tarball, with paths relative
to its root. They are anchors for inspection, not stable line numbers
across releases.

### P1. Two published nodes cannot share one occupied slot in one root

`kernel/cgroup/cgroup.c:6037` creates the directory through
`kernfs_create_dir_ns`. In `fs/kernfs/dir.c:674–686`, allocation uses
the root's locked `ino_idr`. The cyclic allocator in `lib/idr.c:119–137`
starts at a positive ID and can retry from the beginning on exhaustion.
It still requests a free slot. The result forms the low bits of the
node ID. On this build the lock belongs to the root and a successful
slot less than or equal to the last one advances the high component.
The conclusion from PR #138 depends on slot exclusion, so it survives
changes to the high component or search cursor.

### P2. The open anchor keeps the old slot occupied

- Lookup in `fs/kernfs/dir.c:1285` obtains the inode. In
  `fs/kernfs/inode.c:200,250`, initialization takes a node reference
  and lookup uses the projected number with `iget_locked`.
- `fs/open.c:941` retains the file path. The referenced-dentry branch
  in `fs/dcache.c:2733` illustrates why dropping a name from lookup
  need not detach its inode. `fs/file_table.c:520–524` releases path
  references at teardown.
- On removal, `fs/kernfs/dir.c:1539–1554,1596–1622` clears the link
  count through a temporary inode lookup, releases that lookup and
  drops removal references. Clearing the link count does not release
  the open file's path. The eviction hook in `fs/kernfs/mount.c:61`
  reaches `kernfs_put` in `fs/kernfs/inode.c:270`.
- In `fs/kernfs/dir.c:590–618`, final reference release removes the
  IDR entry before deferred reclamation. The second removal at line
  725 unwinds construction failure. A detached directory can lose its
  metric files while its slot remains occupied.

### P3. The comparison preserves the slot

`include/linux/kernfs.h:352–372` projects the node ID through kernel
`ino_t`. The wide branch preserves the full value. Both branches retain
the slot. Follow `fs/inode.c:1502`, `fs/kernfs/inode.c:192` and
`fs/stat.c:89,727` from inode creation to the reported number.
The running kernel's BTF type records show eight bytes each for
`kernfs_node.id`, `inode.i_ino`, `kstat.ino` and `statx.stx_ino`.
The [probe](probe.cpp) stores the number in a 64-bit field. This width
check complements the source trace. It cannot prove reference lifetime.

### Scope remains a separate requirement

The probe uses ordinary mount IDs. See `fs/stat.c:307–313,742–744`
and `fs/namespace.c:231–242` for the two ID domains and ordinary ID
release. Check the same pinned root, mount domain and lookup thread's
namespaces. A new mount or unverifiable scope invalidates comparison
even when the numbers agree. Preserve overlap during both final path
resolution and adjacent sample comparison. A restored path can still
hide an intermediate substitution.

## Reproduction

Use an unprivileged account, Fedora RPM tools, the matching kernel-devel,
binutils, Python 3, cpio, xz and curl. Run the entire block as a Bash script
so a failed check stops execution. Stop on a different build or failed signature
check. Do not install the source package or execute its build scripts.

```bash
set -euo pipefail
k=$(uname -r)
test "$k" = 7.3.11-200.fc44.x86_64
rpm -qf "/boot/config-$k" "/usr/src/kernels/$k/include/linux/kernfs.h" \
    --qf '%{NEVRA} %{SOURCERPM}\n'
rpm -q --dump "kernel-core-$k" | grep -E '/(config|vmlinuz) '
sha256sum "/boot/config-$k" "/boot/vmlinuz-$k"
cmp "/boot/config-$k" "/usr/src/kernels/$k/.config"
findmnt -no FSTYPE,TARGET,FSROOT /sys/fs/cgroup
scratch=$(mktemp -d)
cd "$scratch"
bash "/usr/src/kernels/$k/scripts/extract-vmlinux" "/boot/vmlinuz-$k" > vmlinux
expected=75be87450e5360c6bd872c6ce335b466ca83f591
image=$(LC_ALL=C readelf -n vmlinux | awk '/Build ID:/ {print $NF}')
python3 - "$expected" "$image" <<'PY'
import struct
import sys
from pathlib import Path

expected, image = sys.argv[1:]
notes = Path("/sys/kernel/notes").read_bytes()
offset = 0
running = []
while offset < len(notes):
    namesz, descsz, kind = struct.unpack_from("=III", notes, offset)
    offset += 12
    desc = offset + ((namesz + 3) & ~3)
    end = desc + ((descsz + 3) & ~3)
    if end > len(notes):
        raise SystemExit("Truncated kernel note")
    if kind == 3 and notes[offset:offset + namesz] == b"GNU\0":
        running.append(notes[desc:desc + descsz].hex())
    offset = end

if image != expected or running != [expected]:
    raise SystemExit(f"Build ID mismatch: expected {expected}, image {image!r}, running {running}")
print(f"Verified GNU build ID {expected}")
PY
base=https://kojipkgs.fedoraproject.org/packages/kernel/7.3.11/200.fc44
curl -fsSL "$base/data/signed/6d9f90a6/src/kernel-7.3.11-200.fc44.src.rpm" -o signed.rpm
rpmkeys -Kv signed.rpm
rpm2cpio signed.rpm | cpio -id --no-absolute-filenames '*kernel.spec' '*.patch' '*linux-7.3.11.tar.xz'
sha256sum kernel.spec *.patch linux-7.3.11.tar.xz
grep '^diff --git ' patch-7.3-redhat.patch
tar -xJf linux-7.3.11.tar.xz --no-same-owner
cmp linux-7.3.11/include/linux/kernfs.h "/usr/src/kernels/$k/include/linux/kernfs.h"
```

The script requires exactly one matching GNU build ID from each source
before downloading the RPM. For the independent runtime width check in
`/sys/kernel/btf/vmlinux`, resolve each named member's type through
typedefs and qualifiers to the integer type and inspect its byte size.
These checks describe this boot. A matching release string alone cannot
substitute for either the source comparison or actual pair checks.

## Recommendation

Advance this build to targeted experimental validation only. The
[previous host tests](BOUNDARIES.md) did not record this build ID.
Repeat them with a recorded build ID, independently witnessed deletion
and recreation, retained old handles and a stable worker control.
Test the second Docker layout on an independent host with its own
source evidence. Include namespace and mount changes at both comparison
points and explicit handle loss. Record failures, including any collision
under established overlap, before considering configuration recognition.

No new live restart tests were run for this review. Header equality, build
metadata and source inspection cannot by themselves establish runtime
qualification. ADR-100's session, resource and consumer gates remain open.

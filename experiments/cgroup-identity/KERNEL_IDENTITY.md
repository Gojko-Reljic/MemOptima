# What an open cgroup directory can establish

Research note for [ADR-100](../../DECISIONS.md#adr-100-defer-production-use-of-session-local-cgroup-identity-evidence)
at MemOptima `b11770d`. This is a source review. It grants no production
support and changes no decision, interface or artifact.

**Finding.** For the upstream implementation examined below, two distinct
published kernfs nodes in one root cannot occupy the same allocator slot
while both are referenced by live directory inodes. The slot survives in
the inode number even on the narrower kernel path. This supports a
conditional argument for endpoint identity. It leaves the live probe's
equal-key result at `Unknown` under ADR-100.

## The exact proposition

Consider two successful opens A and B of a cgroup v2 directory. Keep A
open continuously until B is open and both have been checked. Require
exclusive ownership of the descriptors, the same validated kernfs root,
consistent metadata, and the number mapping below. If the reported inode
numbers agree, can A and B designate distinct kernfs nodes?

The answer depends on the lifetime of the **old** node after removal.
Counting successful restarts or observing different numbers after close
cannot establish that lifetime. The following trace uses upstream v6.12.
The links identify files by tag and the text identifies the relevant symbols.

1. **Allocation.** The [cgroup core](https://github.com/torvalds/linux/blob/v6.12/kernel/cgroup/cgroup.c)
   creates a directory through `kernfs_create_dir_ns`. In
   [dir.c](https://github.com/torvalds/linux/blob/v6.12/fs/kernfs/dir.c),
   `__kernfs_new_node` allocates a positive slot with `idr_alloc_cyclic`
   in the root's `ino_idr` under the allocator lock. The slot occupies
   the low 32 bits of the node ID. High bits track allocation cycles.
   The [IDR contract](https://docs.kernel.org/core-api/idr.html) requires
   a free slot. Wrapping the search cannot take an occupied one.
2. **Mapping.** In [kernfs.h](https://github.com/torvalds/linux/blob/v6.12/include/linux/kernfs.h),
   `kernfs_id_ino` returns the full ID for a sufficiently wide kernel
   `ino_t` and the low 32 bits otherwise. In
   [inode.c](https://github.com/torvalds/linux/blob/v6.12/fs/kernfs/inode.c),
   `kernfs_get_inode` passes that number to
   [iget_locked](https://github.com/torvalds/linux/blob/v6.12/fs/inode.c).
   `kernfs_init_inode` takes a node reference and stores it in the inode.
   `kernfs_iop_getattr` uses `generic_fillattr`. The
   [stat path](https://github.com/torvalds/linux/blob/v6.12/fs/stat.c)
   copies the inode number through `kstat` into `stx_ino`.
3. **Retention.** [do_dentry_open](https://github.com/torvalds/linux/blob/v6.12/fs/open.c)
   takes a path reference. A referenced positive dentry retains its inode
   when unlinked from lookup, as illustrated by
   [d_delete](https://github.com/torvalds/linux/blob/v6.12/fs/dcache.c).
   [File teardown](https://github.com/torvalds/linux/blob/v6.12/fs/file_table.c)
   releases the dentry and mount. The
   [kernfs superblock operations](https://github.com/torvalds/linux/blob/v6.12/fs/kernfs/mount.c)
   select `kernfs_evict_inode`, which drops the inode's node reference.
   A handle can therefore preserve identity after the node stops serving
   new metric opens. A failed relative read cannot identify the replacement.
4. **Release.** In `dir.c`, the normal `kernfs_put` path removes the IDR
   entry when the reference count reaches zero. The other removal in node
   construction unwinds failure before publication. Deactivation and
   removal from the visible tree do not by themselves free the slot.
   The relevant boundary is IDR removal, earlier than deferred memory
   reclamation. Closing one descriptor need not free the slot immediately.

Suppose B were a different node with the same reported number. It would
need A's low slot in the same root while A's inode still holds its node.
Allocation excludes that slot. This contradiction requires neither a
nonwrapping generation nor a unique inode value across reboots. It fails
if A was closed before B opened, the number was truncated below the slot
width, the allocator changed, or the roots differ. A cached number and a
later reopen cannot restore overlap.

## Scope of the source comparison

The [historical baseline](../../docs/0.2.0-scope.md) mentions Linux 5.10.
The snapshots below sample upstream tags. They do not cover every stable
update, distributor patch or kernel between tags. The VFS trace above is
specific to v6.12. For each row the narrower comparison checked allocation
and final release, inode acquisition and eviction, and number projection.

| Upstream | Allocation and release | Inode ownership | Projection | Finding |
|---|---|---|---|---|
| v5.10 | [dir.c](https://github.com/torvalds/linux/blob/v5.10/fs/kernfs/dir.c) | [inode.c](https://github.com/torvalds/linux/blob/v5.10/fs/kernfs/inode.c) | [kernfs.h](https://github.com/torvalds/linux/blob/v5.10/include/linux/kernfs.h) | Root IDR, inode reference, low slot preserved |
| v6.1 | [dir.c](https://github.com/torvalds/linux/blob/v6.1/fs/kernfs/dir.c) | [inode.c](https://github.com/torvalds/linux/blob/v6.1/fs/kernfs/inode.c) | [kernfs.h](https://github.com/torvalds/linux/blob/v6.1/include/linux/kernfs.h) | Root IDR, inode reference, low slot preserved |
| v6.12 | [dir.c](https://github.com/torvalds/linux/blob/v6.12/fs/kernfs/dir.c) | [inode.c](https://github.com/torvalds/linux/blob/v6.12/fs/kernfs/inode.c) | [kernfs.h](https://github.com/torvalds/linux/blob/v6.12/include/linux/kernfs.h) | Root IDR, inode reference, low slot preserved |
| v6.18 | [dir.c](https://github.com/torvalds/linux/blob/v6.18/fs/kernfs/dir.c) | [inode.c](https://github.com/torvalds/linux/blob/v6.18/fs/kernfs/inode.c) | [kernfs.h](https://github.com/torvalds/linux/blob/v6.18/include/linux/kernfs.h) | Root IDR, inode reference, low slot preserved |

| Configuration | Evidence and remaining limit | Live equality today |
|---|---|---|
| Wide kernel inode, direct cgroup2 mount | Full ID projection in the reviewed paths. Audit the deployed build and verify scope. | Unknown |
| 32-bit kernel inode | The low slot suffices during overlap. Generation information can be lost. No native 32-bit run was performed. | Unknown |
| 32-bit process on a wide kernel | Process width alone does not select the kernel branch. Verify the statx ABI and end-to-end storage independently. | Unknown |
| Fedora 7.3.11-200.fc44.x86_64 | [Host experiments](BOUNDARIES.md) and local kernel headers agree with the hypothesis. The [Fedora source audit](FEDORA_KERNEL_AUDIT.md) now covers the allocator and eviction path. Runtime qualification remains open. | Unknown |
| Unreviewed vendor tree, remapped filesystem or missing required metadata | No basis for transferring the argument. Reject unverifiable scope. | No positive comparison |

A 64-bit statx field cannot recover information omitted by the filesystem.
The ordinary statx interface describes the returned attributes. The
allocator and reference-count argument is an implementation property.
Do not enable it from a kernel release string or CPU architecture alone.

## Applying the argument to the probe

- [Scope::resolve and key](probe.cpp) check the root, component mount
  IDs and namespace anchors. They request `STATX_INO` and `STATX_MNT_ID`
  with `AT_EMPTY_PATH` and check returned mask bits. Compare device
  major/minor and inode on live handles. Neither a descriptor integer nor
  a Docker ID establishes the allocator domain.
- [statx(2)](https://man7.org/linux/man-pages/man2/statx.2.html) documents
  ordinary mount IDs since Linux 5.8 and unique mount IDs since 6.8.
  [Ordinary IDs can be reused](https://man7.org/linux/man-pages/man5/proc_pid_mountinfo.5.html).
  The [v6.12 mount implementation](https://github.com/torvalds/linux/blob/v6.12/fs/namespace.c)
  allocates and frees the ordinary ID with the mount lifetime. Keep the
  root mount pinned and resolve afresh. A bind mount may expose the same
  inode through a different mount. Reject the scope change before comparing
  keys. Unique IDs would strengthen mount identification only. The probe
  uses ordinary IDs. Never compare the two ID domains interchangeably.
- Keep open references to both mount and cgroup
  [namespaces](https://man7.org/linux/man-pages/man7/namespaces.7.html).
  Verify type and device/inode against fresh references in the thread doing
  lookup. The single-threaded probe uses `/proc/self/ns`. Reassess that
  assumption for workers with different namespace membership. An unchanged
  namespace does not rule out a mount change inside it.
- Apply overlap twice. Compare the read anchor with a fresh resolution
  after collection, then compare the retained previous read anchor with
  the validated current one. The same lifetime premise matters for both.
  Successful equality during revalidation alone cannot certify the pair.
  A candidate mismatch during capture invalidates that candidate. A scope
  mismatch invalidates the batch. Neither is a clean between-sample change.

The [restored-path control](BOUNDARIES.md) temporarily substituted B and
restored A. Equal endpoints are compatible with that history. Even perfect
node identity cannot prove uninterrupted binding, atomic metric reads,
worker continuity or the absence of a Docker restart.

## Evidence to collect before a further decision

1. Obtain the exact distribution source, patch set and build configuration
   for each candidate host. Trace the same symbols, including VFS lifetime
   and statx conversion. Record source revision, kernel and userspace widths,
   mount topology, namespace access and Docker driver. Treat missing evidence
   as an open question.
2. Repeat the [live controls](../../docs/cgroup-instance-experiment.md) on
   independent hosts with systemd and cgroupfs layouts. For a known removal
   and recreation, keep A open, check its key again and open B before
   releasing A. Record scope separately. A same-scope collision between
   independently confirmed distinct nodes falsifies eligibility. Reuse
   only after close does not. No finite run proves absence of collisions.
3. Exercise rebinding, namespace changes, missing statx fields and permission
   loss at both comparison points. Include a narrow kernel and a compat
   process before making claims for either. Require loss of scope to
   invalidate history even if numeric keys agree.
4. Review the resulting evidence per configuration under
   [ADR-100](../../DECISIONS.md#adr-100-defer-production-use-of-session-local-cgroup-identity-evidence).
   Session commit, resource limits and consumer compatibility remain
   separate gates even if the kernel argument holds. The subsequent
   [ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
   defines qualification criteria. No live configuration is qualified.

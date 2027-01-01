# Descriptor ownership across adjacent observations

Source review at `3b5e5da` after PR #144. This note applies
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
to the isolated [probe](probe.cpp). The experiments below are proposals.
No live configuration qualifies. Equal live keys remain `Unknown:equal`.

## What must survive

Consider consecutive observations of A. The previous read anchor must
stay open from its original acquisition through the comparison with the
validated current read anchor. The current anchor must itself survive
collection, final resolution and comparison. If retained, that same
anchor becomes the next predecessor. The temporary final lookup cannot
replace it. The shared root and namespace anchors have a longer lifetime
covering the session.

Three different identities matter on Linux.

- A descriptor number selects a slot that can be reused after
  [close](https://man7.org/linux/man-pages/man2/close.2.html).
- A fresh [open](https://man7.org/linux/man-pages/man2/open.2.html)
  creates an open file description, even for the same directory.
  [dup3](https://man7.org/linux/man-pages/man2/dup.2.html) can replace
  an occupied slot with a reference to another description.
- The probe compares mount ID, device and inode. Two independent opens
  of the same stable directory normally agree on this key. The key
  contains no record of intervening changes to the slot.

The intended pair uses two independently opened descriptions. Requiring
both endpoints to share one description would defeat fresh resolution.
The question is whether each owner kept its own original reference over
the required interval. The [kernel lifetime argument](KERNEL_IDENTITY.md)
also requires a reviewed mapping from the live node to the observed key.

## Trace through the uninstrumented probe

| Site | Ownership and checks | Limit |
|---|---|---|
| `Fd` and `Anchor` | Construction takes the open result before reading the key. If key acquisition throws, the constructed member closes the descriptor. Copying is disabled. A move transfers the number and leaves -1 in the source. | The destructor attempts one close for a nonnegative slot. Its return value is ignored. An out-of-band replacement could cause cleanup to close the replacement. |
| `Scope` | The session holds root, mount namespace and cgroup namespace anchors. Each resolution compares fresh observations with stored identities. | These comparisons do not re-read the three original slots. A failure detected by `validated_root` clears candidate history. The session scope object survives that abort. |
| `resolve` and `collect` | Fresh root and parent descriptors bound lookup. The leaf outlives each relative metric open and read. Each source has a short-lived owner. | Checking the metric mount cannot detect substitution of another leaf on that mount. |
| `Session::scan` | The old cache entry remains while the current leaf is read and resolved again. The final temporary expires after its key comparison. The prior slot is then queried before erasure. | Final resolution compares against the stored current key. It does not re-read the current slot. The prior query observes one instant. |
| Retention and completion | After comparison the old entry is erased. If capacity permits, the current owner moves into the cache. Unique candidates prevent reuse within that scan. An abort clears pending entries and leaves the sequence unset. | The probe advances the sequence before caller output. It has no production sample commit protocol. |

In the ordinary single-threaded path, the reviewed code keeps the old
owner through comparison and has no explicit operation that rebinds its
slot. This conclusion depends on all users of the descriptor table
respecting ownership. Raw integers passed to system calls are borrowed.
Move-only C++ objects cannot enforce that convention on other code.
A future integration would need to account for every closer, replacement,
bulk cleanup operation and concurrent user sharing the table.

## What the existing controls establish

The [scope results](SCOPE_FAULTS.md) and [statx wrapper](scope_hooks.cpp)
distinguish three cases at the prior key query.

- `lost` injects EBADF after a successful underlying call. The candidate
  loses its baseline. No actual slot was freed or recycled.
- `reuse` installs a different directory. The prior key changes, yielding
  `Unknown:metadata`. The independently valid current anchor is retained.
- `reopen` installs a fresh open of the same leaf. The fixture reports
  `Matched` despite the replacement. The current read anchor was already
  open and the directory remained present. This demonstrates a blind
  spot in ownership detection. It establishes neither a gap before the
  current open nor a collision between distinct nodes.

Both replacement cases keep the slot occupied. Correct descriptor counts
can therefore coexist with broken custody. Conversely, observing the same
number after a legitimate eviction says nothing about continuity.

## Applying ADR-101 when evidence is missing

First establish shared scope. If its ownership is uncertain, discard all
affected links and require fresh trustworthy scope before recovery.
Clearing a candidate map alone cannot repair a compromised session anchor.
For isolated loss of the current read anchor, discard that observation
and its predecessor. For isolated prior loss, the relation is Unknown.
Only an independently valid current observation may seed fresh history.
If the affected set cannot be bounded, do not assume the fault is local.

Only compare stable keys after validating both endpoints, ownership,
scope, exact path, canonical ID and adjacent accepted sequence numbers.
Different comparable keys support Changed. Equal keys still require
configuration qualification for Matched. Retention and successful sample
commit govern the next baseline. Neither outcome proves uninterrupted
path binding, atomic reads or a Docker restart.

## Proposed fixture experiments

Start with two stable candidates A and B in a disposable unprivileged
process. Run each case in both orders of failure (target A, then target B
in a separate run). Compare the plain probe with a pass-through build.
Use the [six-scan sequence](SCOPE_FAULTS.md#method) for baseline,
retention, fault, recovery, confirmation and release.

| Injection point | Control or fault | Evidence to collect |
|---|---|---|
| Between scans, before the next leaf open | Leave the predecessor alone, then separately replace it with a fresh open of the same path or another directory. | Establish the replacement order independently of the key. Contrast the early replacement with the existing late injection. |
| Between scans, before reopening the path | In a dedicated harness release the last owned reference, remove the fixture leaf and recreate it. Run a paired control retaining the old reference. | Record whether any reference survived. Separate post-close reuse from overlap. Never require the filesystem to recycle an inode. |
| After initial resolution, before reads and separately before final validation | Substitute the current slot with another fixture leaf on the same mount while leaving the original path intact. | Trace the actual source of relative opens and the anchor retained on recovery. A valid final path alone cannot validate substituted reads. |
| Between scans, one session anchor at a time | Replace the retained root or namespace slot while leaving fresh lookups unchanged. | Check for stale cached scope acceptance across both candidates. End the compromised session and verify fresh baselines in a new one. |
| After normal eviction or abort | Allow ordinary slot reuse with no stale owner. | Verify that neither the reused number nor earlier pending results extend history. |

Record a monotonically increasing acquisition ID per fresh open in the
test harness. Track slot, role, owner transfer, duplicate source, release,
sequence and ordering relative to reads and comparison. A move preserves
the acquisition ID. A duplicate shares the source description. A reopen
gets a new ID. Require exactly one intended injection and complete traces
of relevant operations. Missing coverage makes a trial inconclusive.
Avoid keeping extra directory references for observation since these
could prevent the very lifetime gap under test.

Restrict replacements to verified test-owned slots and disposable
targets. Never close a slot behind a live owner and let unrelated opens
reuse it. Use a separate owner-aware harness for actual release and
recreation. Keep all injections away from live cgroups and host namespace
changes. Check cleanup against the measured empty baseline and compare
both candidates on every scan.

Report observed probe output separately from ADR-101 eligibility.
A fixture match after known ownership loss documents a limitation.
A clean run cannot establish continuous custody outside the traced path.
The [independent host requirements](QUALIFICATION_REVIEW.md#evidence-requiring-another-host)
and exact-build review remain open. No runtime mechanism is selected here.

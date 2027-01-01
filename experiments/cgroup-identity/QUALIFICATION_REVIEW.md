# Cgroup endpoint identity after the Fedora controls

Assessment at MemOptima `83f1e85` against
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
and [ADR-100](../../DECISIONS.md#adr-100-defer-production-use-of-session-local-cgroup-identity-evidence).

**Recommendation: continue isolated validation.** No live configuration
qualifies for `Matched`. The next local experiment can test missing
evidence while independent host coverage is arranged. This review
changes no decision, interface, support policy or artifact.

## What the evidence covers

| Evidence | Established within its scope | Remaining limit |
|---|---|---|
| [#138 upstream trace](KERNEL_IDENTITY.md) | Four upstream tags preserve the allocator slot in the inode projection. The v6.12 trace connects an open directory to node lifetime. | The argument requires a common root and continuously overlapping handles. It does not cover every downstream build. |
| [#139 qualification criteria](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches) | Configuration evidence and evidence for the actual pair are separate prerequisites. | Approval of the criteria qualified no configuration. |
| [#140 Fedora source audit](FEDORA_KERNEL_AUDIT.md) | The image, running build ID, distribution sources, patches and native field widths support the three premises for the audited build. | The audit did not rebuild the kernel or establish runtime recognition. |
| [#141 live controls](FEDORA_CONTROLS.md) | On one Fedora systemd host all ten between-scan replacements returned Changed. The two other replacements exercised failed revalidation and eviction. All twelve had distinct old and new keys during overlap. | No independent host, live cgroupfs layout or positive live match was tested. The controller retained its own witness across replacement after probe eviction. |

The reference is native x86-64 Fedora `7.3.11-200.fc44.x86_64`, GNU
build ID `75be87450e5360c6bd872c6ce335b466ca83f591`. Earlier
[boundary controls](BOUNDARIES.md) cover synthetic layouts, restored
paths, self-bind and churn with and without retained descriptors. They
lack the recorded build ID of the later run. A no-retention run without
observed reuse cannot demonstrate how the collector handles actual reuse.
Neither synthetic layout counts as an independent Docker host.

## Two points where evidence can fail

1. **Current observation.** The read anchor must survive an independent
   final resolution after collection. A failed check prevents this
   candidate from seeding a verified window. A replacement here is
   inconclusive for the between-sample relation.
2. **Adjacent comparison.** A validated current endpoint needs a
   continuously retained predecessor from the immediately preceding
   committed sample. If only that predecessor is lost, the current result
   is Unknown. The independently valid current endpoint may seed a new
   window after commit. Never reopen the old path to recreate overlap.

Scope is shared across candidates. A failure to establish the common
root or namespace can affect every comparison in the batch. A failure
limited to one leaf need not invalidate an unrelated leaf. Distinguish
these by the operation that failed as well as the error number.

### Historical finding before the shared-scope fix

The [scope regression report](SCOPE_FAULTS.md) records the subsequent
reproduction and correction. The analysis below describes the earlier probe.

In [probe.cpp](https://github.com/Gojko-Reljic/MemOptima/blob/70a2ca557eb649b1e77c5a914bdc27d1ff043421/experiments/cgroup-identity/probe.cpp), `key` raises ENOTSUP for missing STATX_INO
or STATX_MNT_ID. `Scope::check_scope` reports EXDEV when successfully
read namespace identities differ. An open denied before that comparison
can raise EACCES instead. In the per-candidate catch, `Session::scan`
erases the failing key but clears the whole cache only for EXDEV, EMFILE
or ENFILE. This concerns failures after session construction.

Consequently, a transient error reading shared scope for the second
candidate could leave the first candidate's pending comparison in the
report and its anchor in the cache. The [live namespace switches](fedora_controls.py)
exercise detected changes. The [permission control](check.py) denies
access to memory.current. Neither establishes the behavior when shared
scope itself becomes unreadable. This is a source-level finding about
the experiment. No production defect or executed fault case is claimed.

## Next local experiment

Use the isolated fixture probe and a separate instrumented build. Start
with two distinct candidates A and B in deterministic order. Establish
a baseline, then fault B after A has been processed. Repeat with the
fault on the first candidate. Record the operation reached, the returned
mask or errno, both relations, retained count, actual descriptor count
and two recovery scans. Verify the injection happened. An unreachable
hook supplies no evidence.

| Fault or control | Check under ADR-101 |
|---|---|
| Clear STATX_INO, then STATX_MNT_ID in separate successful responses for the fresh leaf or final resolution. Also deny leaf traversal. | No positive comparison for B. No B baseline. On recovery B starts fresh. Verify A independently. |
| Repeat missing fields and access denial on the retained predecessor after successful current validation. | B cannot link backward. A valid retained B may start a new window. Record if the probe conservatively discards it. |
| Deny reopening a namespace or omit required metadata on the shared root at initial or final resolution. | No pending link in the affected scope survives. Verify A as well as B and require fresh baselines after scope is reestablished. |
| Rebind a mount or switch namespace before final resolution and separately after resolution before prior-key comparison. | Establish which checks observe each change. Record unchecked intervals. A retry in a different scope cannot inherit history. |
| Evict a handle, then simulate stale metadata and descriptor-number reuse separately. | A numeric descriptor alone cannot authorize a comparison. Check ownership and cleanup without closing unrelated process descriptors. |
| Restore the original path before revalidation and run unchanged controls. | Endpoint equality can coexist with an intermediate substitution. A fixture match cannot authorize live equality. |

Use controlled syscall failures where changing host permissions would be
unsafe. Label injections separately from real permission changes. Compare
against an unmodified control run. On a shared-scope abort compare the
descriptor count with the empty baseline. On a local failure account for
every surviving valid anchor. Record discrepancies before proposing any
change to the probe. No second host is needed for these checks.

## Recognizing reviewed configurations

The [Fedora runner](fedora_controls.py) verifies the release, active and
installed build IDs, Docker driver and local image before its run. This
is a laboratory precondition. A future collector cannot assume Docker
socket access, a readable boot image, kernel-devel or a specific image.

For a later owner review, separate three questions.

- **What was reviewed?** Bind each evidence record to the exact build,
  source and patches, relevant configuration, kernel and process ABI,
  filesystem view, layout, collector flags and metadata mapping. Document
  the effect of live patches and changes to the collector itself.
- **What can this process verify?** Demonstrate how an unprivileged
  process can identify the running build and verify the actual cgroup2
  view, lookup thread's namespace anchors and mount ID domain. Include
  inaccessible notes, an unknown build with the same release string,
  mismatched ABI, ambiguous layouts and unreviewed live patches as
  negative cases. A build ID alone does not establish all these facts.
- **What can change during a session?** Keep configuration recognition
  separate from per-observation scope and ownership checks. If required
  evidence disappears, do not extend verified history. Reestablish scope
  and a fresh baseline before considering a later pair.

No recognition mechanism is selected here. If the required facts cannot
be established within the existing privilege model, keep live equality
Unknown. Keep host identifiers out of portable records and replay.

## Evidence requiring another host

Use an independent host with rootful Docker, unified cgroup v2 and the
cgroupfs driver. Record its own source audit, build ID, ABI and mount
view. Verify actual PID membership and the discovered Docker directory.
The current runner pins Fedora and systemd and the [Docker helper](../../tests/experiments/cgroup_instance.py)
expects a system.slice scope. Reusing them unchanged would reject the
second layout. A separate experimental adapter needs independent
membership checks before the results can be compared.

Repeat stable, worker, restart, stop/start, mid-read replacement,
post-close and recovery controls with independent evidence of removal
and recreation. Establish whether the host exposes the same link-count
and metric behavior before using those observations as witnesses.
Reject a same-scope collision under proven overlap. Report reuse after
close separately. If both build and driver differ, the second run covers
another configuration but cannot isolate which difference caused a
discrepancy. Use a matched-build comparison to investigate such a result.

## Decision boundary

Review local failure results, independent live evidence and runtime
recognition together before requesting an owner decision on any exact
configuration. Even a qualified pair would establish endpoint identity
only. Session commit and write failure recovery, full scanner and writer
resource bounds, module interfaces, portable encoding and consumer
compatibility remain separate ADR-100 requirements. Existing schema 1
and 2 histories and reports cannot acquire verified links retroactively.

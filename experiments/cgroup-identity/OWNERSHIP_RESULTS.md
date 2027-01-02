# Descriptor ownership findings and next decision

Review of the [five planned experiments](DESCRIPTOR_OWNERSHIP.md) at
`8ae1a06` after PR #150. This document synthesizes recorded results.
It introduces no new trial, architecture decision or live qualification.

**Recommendation.** Keep equal live keys Unknown under
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches).
Before designing a production collector, specify who can change the
descriptor table during a scan and between scans. The experiments
show where a violation matters. They do not establish that one occurs
in production.

## Evidence by lifetime

| Experiment | Observation | Limit of the inference |
|---|---|---|
| [#146, retained leaf](EARLY_REPLACEMENT.md) | Reopening the same leaf gave Matched. Substituting another directory gave Unknown:metadata for that candidate. | The same-path replacement opened before the old reference was displaced. It did not demonstrate an interval without a reference. |
| [#147, last owned reference](LAST_REFERENCE.md) | All 2,048 release rounds reused the descriptor number. No inode reuse was observed in 4,096 total rounds on tmpfs and Btrfs. | These ordinary directories cannot establish the cgroup2 lifetime or number mapping. |
| [#148, current leaf](CURRENT_SUBSTITUTION.md) | Early substitution redirected all 16 reads for the selected candidate. Late substitution redirected none. Both gave Matched on scan 3 and Unknown:metadata on scan 4. | The probe read marker bytes. No production metric, artifact or forecast was evaluated. |
| [#149, shared scope](SHARED_OWNERSHIP.md) | Both candidates matched on scans 3 and 4 after each substitution. Explicit session renewal gave two Unknown:first results. | Fresh lookups remained stable. The process did not switch namespaces. Renewal was imposed by the driver. |
| [#150, ordinary cleanup](EVICTION_REUSE.md) | No comparison crossed eviction or explicit batch abort in 48 fixture processes, including observed slot reuse. | The controls covered normal ownership and a deliberate batch abort. They did not exercise a failed production commit. |

The counts use different units and workloads. They cannot be combined
into a failure rate. The substitutions deliberately changed slots within
the process. No trial demonstrates an external trigger or estimates how
often ownership might be lost.

## Why detection time matters

The [probe](probe.cpp) compares a fresh final lookup with a key saved
before collection. It queries the previous leaf through its retained
slot, but the current leaf becomes that predecessor only on the next
scan. This explains the delay in #148. By then the earlier reads have
already occurred. A later warning cannot validate those bytes.

The shared anchors follow a different path. Fresh root and namespace
keys are compared with stored identities. The [scope regression](SCOPE_FAULTS.md)
covers an error establishing fresh scope. In #149 those lookups still
succeeded while a retained slot had changed. Waiting for one more scan
therefore provided no equivalent detection in the observed window.

### Applying ADR-101 to a known loss

| Evidence available before accepting a pair | Consequence |
|---|---|
| Only the predecessor is compromised | Keep the relation Unknown. An independently valid current endpoint may start fresh after successful commit and retention. |
| The current anchor is compromised during validation | Discard the affected observation and its predecessor. Do not retain the current anchor as a baseline, even if the reads preceded detection. |
| Common scope cannot be established | Invalidate all affected links. Reestablish trusted scope before starting fresh. Clearing the candidate cache alone leaves the session anchors in place. |
| A candidate was evicted or a batch aborted normally | Preserve only independently eligible history. A reused slot supplies no predecessor. An aborted batch supplies no pending result. |

These are interpretation rules for a future decision. The fixture
outputs above show what the current prototype actually reported.

## Options for owner review

1. **Constrain ownership by construction.** Audit every user of the
   descriptor table, including callbacks, cleanup paths and concurrent
   users. Keep ownership transfers explicit and borrowed access bounded.
   This option requires an argument covering the full retention interval.
   A move-only owner alone does not exclude other code changing a slot.
2. **Add targeted rechecks as experimental diagnostics.** Re-read the
   retained shared keys and current key before accepting results. Test
   whether changed targets in #148 and #149 are detected in the same scan.
   Equal-key replacement in #146 and changes restored between checks
   would remain unresolved. Include lookup cost and failure handling.
3. **Evaluate a dedicated collector process if shared access cannot be
   bounded.** Review which descriptors it inherits, who can modify them,
   and what happens to pending observations and history on process loss.
   This adds lifecycle, communication and resource costs and still needs
   an ownership argument inside the process.

Prefer assessing option 1 first. Use option 2 only as a supplemental
check. If the owner set cannot be bounded, evaluate option 3 or keep
integration deferred. None of these options is selected for implementation.

## Remaining gates

The next proposed deliverable is an ownership analysis identifying each
owner, borrower, release point, failure boundary and unverified assumption.
Use #146, #148 and #149 as negative controls and #147 and #150 to check
that ordinary release and recovery still work. Any new module boundary
or contract requires a separate approved decision before implementation.

Independently, retain the [configuration review](QUALIFICATION_REVIEW.md)
and [Fedora controls](FEDORA_CONTROLS.md) as the starting point for
exact-build recognition and independent host evidence across Docker
layouts. Local descriptor tests cannot satisfy these requirements.
ADR-100's commit, recovery, resource and consumer requirements remain
open. No verified restart classification follows from endpoint equality.

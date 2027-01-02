# Can the collector preserve descriptor ownership by construction?

Source review at `c6a1bcb` following the [five experiment results](OWNERSHIP_RESULTS.md).
This analysis covers the standalone probe and the built-in schema-v2
sampling path. It proposes questions for an owner decision. It does not
approve an interface, select a runtime mechanism or qualify live matches.

**Finding.** The current reader has a local owner for each directory and
metric file. Its lifetime ends too early to establish overlap between
samples. The probe extends that lifetime, but a successful scan precedes
sample acceptance. A viable design needs both an uninterrupted owner and
an explicit point at which a pending observation can enter history.

## Production ownership today

Follow one candidate through the built-in CLI. The review distinguishes
the object responsible for closing a descriptor from code that only
uses it during a call.

| Stage and source | Owner and borrowers | Release or transfer |
|---|---|---|
| [CLI dependencies](../../src/cli/application_runner.cpp) | The command keeps the detected environment alive. The scan callback borrows it. The sampling SIGINT handler sets a stop flag. | No retained candidate descriptor passes through these callbacks. The command restores the prior handler after the runner returns. |
| [Discovery](../../src/linux/cgroup_v2/docker_container_scanner.cpp) | The v2 scanner supplies the root and relative path to [collection](../../src/linux/cgroup_v2/cgroup_memory_v2_collection.cpp). | The path identifies where to look. The returned memory data supplies no open predecessor for another scan. |
| [Directory traversal](../../src/linux/cgroup_v2/schema_v2_cgroup_memory_collector.cpp) | In the built-in reader, local FileDescriptor current owns the root. Each openat borrows the current slot while opening the next component. | Move assignment closes the previous component after the next open succeeds. Early returns destroy the local owner. Success moves the final directory into the reader. |
| Source reads in the same reader | read_source borrows the directory for openat. Its local file owns the result and lends the number to read, including retries. | The file closes on return or unwinding. The reader owns the directory through the source loop and any final memory.current read. The convenience overload destroys the reader on exit. |
| [Session runner](../../src/sampling/session_runner.cpp) | The runner owns the output writer. It calls dependencies for collection, clocks, waiting and stop checks. It receives a serialized sample before reserving terminal space. | No live input directory accompanies the serialized record. The completed count advances only after successful write_record. |
| [JSONL writer](../../src/sampling/jsonl_writer.cpp) | Creation owns the raw output descriptor until fdopen succeeds. The writer then owns the stream. Record writes borrow that stream. | The permission and fdopen error branches explicitly close the raw descriptor. Explicit close, replacement of an owned stream by move assignment, or destruction closes the stream. The writer has no authority over candidate slots. |

The final memory.current read can revise provisional source availability.
It reads through the same directory. It does not resolve the path again
or establish continuity across samples. The overload accepting a caller's
source reader borrows that reader. Its implementation and lifetime need
their own review. The built-in reader's cleanup cannot be assumed for it.

## Experimental lifetimes and gaps

The [probe](probe.cpp) uses a move-only Fd. A move invalidates the source.
An Anchor owns the descriptor before acquiring its key, so failed key
construction unwinds the descriptor. Destruction attempts one close on
a nonnegative slot. That closes whatever occupies the slot at that time.
The owner object alone cannot detect an intervening replacement.

| Reference | Required interval and borrowers | End of ownership in the probe |
|---|---|---|
| Root and two namespace anchors | Scope construction through the last dependent comparison. Resolution compares fresh keys with stored identities. | Session destruction or construction failure. Clearing the candidate cache leaves Scope alive. |
| Fresh namespaces, root and layout parent | Temporary namespace comparisons and each resolution's relative opens. | Temporary destruction and scope exit, including failure. The returned leaf survives resolution. |
| Current leaf and metric files | collect borrows the leaf. Each source owner spans its key check and bounded reads. The leaf remains alive through final resolution and prior comparison. | Source owners close per iteration. The leaf moves into the cache if admitted, otherwise it closes on exit from the candidate block. |
| Final lookup | A distinct temporary anchor supplies the revalidation key. | Destruction at the end of the comparison expression. It never replaces the read anchor. |
| Previous leaf | The cache owns the prior read anchor across adjacent scans. Its key is queried while the validated current anchor is live. | Erasure after comparison, loss of eligibility, eviction, local error, cache reset or session destruction. |
| Pending leaf | The cache holds the new owner in place. Unique candidate keys prevent a second comparison against it in the same scan. | Batch abort clears pending entries. On success the probe advances its sequence before caller output. It has no production acknowledgement. |

## Conditions for a bounded ownership argument

For each retained slot, identify one closer and account for every user
from acquisition to release, including time between scans. Moving an
owner must preserve the original open reference. A borrower may use the
reference only within its documented interval. It must neither store the
number for later use nor close or replace it. A fresh lookup can validate
an endpoint but cannot repair a missing interval.

The reviewed built-in sampling path is synchronous. The CLI stop handler
does not close descriptors. These observations cover only that wiring.
They do not constrain an embedding caller, replacement dependencies,
other threads, callbacks invoked during waits or output, signal handlers
installed elsewhere, or process-wide descriptor cleanup. Those users
can matter even when they receive no candidate number as an argument.

A future review would need an inventory of code sharing the descriptor
table, its close and replacement operations, its ability to reenter the
collector, and its behavior during cancellation and teardown. Include
bulk cleanup and inherited or duplicated references in that inventory.
Record where each restriction is enforced and which assumptions depend
on the host application. If a participant cannot be bounded, exclusive
custody remains unproven for that configuration.

## Proposed responsibility split for evaluation

- **Collection** would own lookup and reading. Only the original read
  anchor could accompany a validated candidate into pending state.
  Metric source availability remains a separate decision.
- **Session-local history** would own shared anchors, prior entries and
  pending entries. It would enforce adjacency, admission and invalidation
  without exposing raw slots to the writer, clock or consumer.
- **Sampling coordination** would decide whether the sample was accepted
  or abandoned. It would communicate that outcome exactly once before
  another comparison. Teardown without a decision would abandon pending
  state. The writer would continue to own only its output stream.

These are responsibilities for analysis. No new module or callable
interface is defined here.

### Acceptance boundary and failure cases

Consider accepted sample N followed by a successful scan for N+1.
Serialization, terminal reservation or record output can still fail.
Writing a failure terminal for a size-limit rejection leaves the count
at N. Promoting N+1 during collection would let an unaccepted observation
become a predecessor. The existing count increment after record write
and flush is a candidate logical acknowledgement. Crash durability and
later terminal or close errors require separate treatment. The test
probe's explicit abort does not exercise those writer failures.

| Condition | Conservative consequence under ADR-100 and ADR-101 |
|---|---|
| Prior custody alone lost | Unknown for this pair. Only an independently valid, retained and accepted current observation may seed history. |
| Current custody lost or final resolution conflicts | Discard the candidate and predecessor. A later successful lookup cannot validate earlier reads. |
| Shared custody uncertain or affected set unbounded | Invalidate all affected links. Reestablish trusted scope before a fresh baseline. Cache clearing alone cannot restore the original anchors. |
| Sample abandoned, rejected or never acknowledged | Discard pending comparisons and prevent history crossing the missing sample. Do not treat a terminal record as sample acceptance. |
| Only successor retention fails | An otherwise valid accepted comparison may stand. Leave no predecessor for the next pair. |
| Budget unknown or session ends | Stop admission when capacity cannot be established. Release session-owned state at teardown. No history crosses sessions. |

Count prior and pending owners together, including temporary overlap and
output resources when measuring peak use. In-place replacement can avoid
two complete caches if older entries are never consulted after their
candidate is processed and rejection invalidates affected history.
The fixture's descriptor counts do not establish production headroom,
kernel memory cost or rollback behavior.

## Recommendation for a possible ADR-102

First decide whether a restricted, auditable execution context can be
specified for an experimental owner. Require a concrete owner and borrower
inventory, a non-reentrant lifetime model, explicit abandonment semantics
and a measured resource envelope. Keep production integration deferred.
If the shared table cannot be bounded, evaluate a separate process with
its own inheritance, failure and communication review before proceeding.

Use the following evidence to challenge a future proposal.

1. Explain which enforced constraint excludes the substitutions in
   [#146](EARLY_REPLACEMENT.md), [#148](CURRENT_SUBSTITUTION.md) and
   [#149](SHARED_OWNERSHIP.md). Rechecking keys can help detect drift.
   It cannot distinguish every same-target reopen or undo earlier reads.
2. Preserve ordinary release and recovery in [#147](LAST_REFERENCE.md)
   and [#150](EVICTION_REUSE.md). Exercise rejection after collection,
   stop requests at each boundary, failed writes, lost acknowledgement,
   duplicate completion, reentry and teardown with pending owners.
3. Demonstrate that no rejected pair reaches a consumer and that no
   abandoned anchor can seed another session. Measure peak and residual
   descriptors under pressure, including the writer and callback paths.

The [configuration review](QUALIFICATION_REVIEW.md) remains independent.
Even a complete ownership argument cannot by itself qualify a live key
or establish a Docker restart. Equal live keys remain Unknown under
[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches).

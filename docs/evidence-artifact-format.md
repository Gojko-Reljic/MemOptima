# MemOptima Evidence Artifact Format

MemOptima writes one local JSON Lines (`.jsonl`) evidence artifact for one explicit sampling session.
JSON Lines means that every physical line is one complete JSON object. Earlier complete lines remain
readable if a later interruption prevents a final line.

Every record has `record_type` and `schema_version`. The sampler defaults to version `1`.
Passing `--schema-version 2` selects version 2 for all records, including the terminal record.
Record keys have a stable writer order, but consumers must select fields by key name.

### Version 2 in the C++ typed stream

Both traversal functions accept version 2 when the sink overrides
`ArtifactSink::accepts_schema_v2()` to return `true`. The default sink, the standalone record
parser and `load_artifact_catalog` still accept only version 1. Inspection, trend analysis,
single-artifact forecasting and forecast evaluation accept both versions. A session must use one version throughout.
A sink that declines version 2 receives no callbacks for a version-2 session.

For version 2, `ArtifactContainerObservation::schema_v2_memory` retains each signal as an observed
value, a metric that the kernel does not expose, or an unavailable source. Index the signals by
`ArtifactMemoryMetric`. The two scan-entry counts are present only for version 2. Their checked
sum populates `skipped_container_count`. See ADR-071, ADR-074, ADR-077 and ADR-080 in
[DECISIONS.md](../DECISIONS.md) for wire rules and compatibility requirements.

### Migrating a version-1 reader

Keep historical artifacts in their original version. Changing the version number cannot recover
local event counts, source diagnostics or the two scan counts from a version-1 sample.

1. List the signals required by the consumer before opting in. Use the existing projection for
   shared fields. On version 1, the optional version-2 memory and count fields are empty. Treat
   missing information as unknown and skip analyses that require it.
2. On version 2, read the typed signals and check their alternatives before doing arithmetic.
   A finite limit carries bytes and an unlimited limit has no numeric ceiling. PSI averages
   use hundredths of one percent. Divide by 100 for display. PSI totals remain microseconds.
3. Keep hierarchical `events` separate from `events_local`. A source failure explains every
   null from that source. An unexposed metric explains only its own null. Neither represents
   a measured zero. Version 2 omits the version-1 container `assessment` object.
4. Use either the two scan-entry counts or their compatibility sum. Adding all three would
   double-count skipped entries. Commit results only after traversal succeeds and check
   `incomplete` before assuming the session ended normally.

The [reference session](../tests/fixtures/schema_v2.jsonl) exercises all 37 signals. In the
second sample, `memory.psi.some` remains available while `memory.psi.full` is not exposed.
The failed `memory.events.local` read leaves all six local counters unavailable. The hierarchical
counters still have values. Both samples have two invalid entries and three omitted entries.

The remaining sections describe the default version-1 format.

## Validation and input integrity

Consumers apply the I-JSON unique-member rule: every JSON object in an evidence record must use
each member name at most once. The comparison happens after JSON escape decoding, so `"a"` and
`"\u0061"` are the same member name. JSON Unicode normalization is not applied. A record with a
duplicate member is rejected with `duplicate_key` before schema validation.

Evidence records allow at most 64 simultaneously open JSON objects or arrays. A deeper value is
rejected with `nesting_too_deep`. The reader reports `invalid_json` only for syntactically invalid
JSON; it does not use that code for either of these stricter input-integrity failures. Traversal
diagnostics use stable bracketed codes, including `duplicate_key` and `nesting_too_deep`.

Validation diagnostics include a physical line number and JSON path. Paths can contain untrusted
member names, so every terminal consumer must escape them before display.
After the first validation diagnostic, traversal continues schema validation but does not evaluate
record lifecycle rules or deliver later records to consumers. If reading then stops before the
validation-diagnostic limit is reached, the accumulated validation diagnostics are followed by a
separate `Reading stopped: ...` input diagnostic without a physical line number.

Specific schema-v1 text fields accepted by a reader are at most 4,096 bytes: container and
discovery-warning `cgroup_path`; discovery-warning `detail` and `code`; unavailable-metric and
unavailable-evidence `source`, `detail`, and `code`; legacy finding `recommendation` and `code`;
legacy finding-evidence `code`; and terminal failure `detail`. `failure.code` is instead validated
against its closed set of known values. The existing `application_version` rule remains stricter:
one through 64 printable ASCII bytes. Readers reject an overlong bounded value as `invalid_value`;
schema version remains `1` because the writer has always produced values well below this defensive
input bound.

## Record lifecycle

A normally completed artifact has this order:

```text
session_start
sample
sample
...
session_end
```

There is one `sample` for every completed collection attempt. An empty `containers` array is valid:
it means no supported rootful Docker cgroup was discovered at that instant. A missing `session_end`
means the artifact is incomplete and must not be treated as a normally closed session.

## Value conventions

- Timestamps are UTC ISO 8601 values with millisecond precision, for example
  `2026-11-13T14:30:15.123Z`.
- Unsigned 64-bit byte values, counters, PSI totals, and durations are decimal JSON strings.
- PSI averages are JSON numbers from `0` through `100`.
- An unreadable metric is `null`; its source, stable code, and detail are in `unavailable_metrics`.
- A literal cgroup limit of `max` is the JSON string `"max"`, not `null`.

## `session_start`

The first record contains the application version, requested count and interval, 512 MiB output
limit, required `0600` permissions, the per-record flush contract, and
`host_identifiers_included: false`.

`application_version` is one through 64 printable ASCII bytes. `requested_sample_count` is a
positive unsigned 32-bit JSON number.

## `sample`

Every sample contains a one-based `sample_sequence`, `planned_offset_ms`, `captured_at_utc`, and
`schedule_delay_ms`. The delay measures how late collection began relative to its fixed-rate
deadline; it does not invent skipped collection attempts.

Each container contains `container_id`, `cgroup_path`, `memory`, and `assessment`. `memory` keeps
the raw cgroup snapshot: current memory, `memory.high`, `memory.max`, events, anonymous and
file-backed composition, swap use, complete PSI `some` and `full`, plus unavailable metrics. The
assessment keeps its risk, coverage, findings, evidence, recommendations, and unavailable evidence.

`skipped_container_count` is an aggregate count of Docker cgroup scan entries that were not
retained. It is not an exact count of unique containers and does not identify whether an entry was
omitted because of the retention limit or another discovery condition.

`discovery_warnings` remains in the matching sample. Each item has `code`, `cgroup_path`, and
`detail`.

`container_id` is exactly 64 hexadecimal characters; readers accept either ASCII letter case and
the writer emits lowercase. `sample_sequence` is a positive unsigned 32-bit JSON number.

## `session_end`

The terminal record has `outcome`, `completed_sample_count`, `ended_at_utc`, and `failure`.

| Outcome | `failure` | Meaning |
|---|---|---|
| `completed` | `null` | All requested samples were written. |
| `interrupted` | `null` | The user stopped the session with `Ctrl+C`. |
| `failed` | object | The artifact could not complete after creation. |

Failure codes are `output_size_limit_reached`, `output_write_failed`, and `output_flush_failed`.
`completed_sample_count` is an unsigned 32-bit JSON number. If an I/O problem prevents the
terminal record itself, its absence marks the artifact incomplete.

## Privacy and durability

The artifact contains no hostname, user name, IP address, machine ID, or derived host identifier.
It necessarily retains Docker container IDs and cgroup paths to identify observed workloads.

Every complete record is flushed before the next attempt. This does not promise physical disk
persistence after abrupt power loss. The artifact retains observations and point-in-time
assessments. MemOptima 0.6.0 can derive a conservative estimate of a finite `memory.max` crossing
only when the artifact provides sufficient continuous evidence; it does not predict an OOM event,
diagnose a leak, certify workload health, recommend a change, or apply an action.

## Forecast consumers

`memoptima forecast evidence <FILE>` accepts either version through the typed adapter. It reads
only the canonical Docker ID, current memory and maximum memory from each container. The
adapter owns the projection for both versions. Optional signals must still be valid, even
when they do not influence the estimate.

A forecast requires at least three observations spanning ten seconds of actual UTC capture
time, one continuously observed container, strictly increasing timestamps, available
`memory.current`, and a stable finite `memory.max`. A literal `"max"` is a normal unlimited limit
and makes the memory-limit forecast not applicable. Missing or inconsistent metrics produce an
explicit unavailable reason rather than a best-effort estimate.

## Reader limits

Every evidence consumer accepts only a regular non-symbolic-link file. The reader limits both one
physical line and the artifact's aggregate physical input to 512 MiB. Newline bytes count toward the
aggregate limit; an artifact exactly at the limit is accepted. The bound prevents a malformed or
untrusted local artifact from causing unbounded memory or disk input work. It does not alter the
schema-v1 format or the sampler's separate 512 MiB output limit.

# MemOptima Architecture

## Authority and scope

This reference describes the architecture for MemOptima 0.12. See the
[roadmap](PROJECT_ROADMAP.md) for product direction and the [decision log](DECISIONS.md)
for approved contracts.

## Runtime flow

Live commands read Linux measurements and present snapshots or assessments directly.
Retained evidence follows a separate path.

```text
Docker discovery → selected cgroup collector → bounded sampling → v1 or v2 JSON Lines
                                                                     ↓
                                                    validation and typed traversal
                                                                     ↓
                             inspection, single-artifact forecast or manifest analysis
                                                                     ↓
                                                            CLI presentation
```

## Logical modules

| Module | Responsibility | Must not depend on |
|---|---|---|
| `linux/` | `/proc`, cgroup v2, and Docker discovery adapters | CLI formatting or forecast policy |
| snapshot models | Typed measurements and individual metric availability | Filesystem, JSON, or terminal APIs |
| `analysis/` | Pure point-in-time pressure and cgroup assessment | Docker discovery, file I/O, JSON, or CLI |
| `artifact/` | Shared schema-v2 wire vocabulary and diagnostic definitions | Linux I/O, sampling, or readers |
| `sampling/` | Bounded collection orchestration and evidence serialization | CLI formatting |
| `evidence/` | Bounded safe input opening, schema/lifecycle validation, typed streaming, manifests and catalogs | Forecast or recommendation policy |
| `forecast/` | Forecast calculations and single-artifact forecast service | Raw filesystem input, Docker, JSON, or CLI |
| `trends/` | Cross-session comparability, epochs, and trend calculations | Filesystem, JSON, or CLI |
| forecast evaluation | Bounded temporal holdout and aggregate accuracy metrics | CLI presentation or raw filesystem input |
| application use cases | Wire validated inputs, domain services, and stable result contracts | Terminal presentation details |
| `cli/` | Argument parsing, dependency wiring, and presentation | Domain implementation details |

The current build uses `memoptima_core`, `memoptima_cli_support`, and the executable. Logical
boundaries are enforced by these rules before any optional future split into additional CMake targets.

## Dependency direction

CLI handlers call application services. Services connect the public evidence stream
to domain analyzers. Both manifest services depend on the evidence catalog. Forecast
evaluation does not import a trends catalog. The trend analyzer and evaluator share
the memory-current forecast model. JSON parsing and filesystem operations stay outside
the analyzers. Sampling and evidence validation share the artifact vocabulary.

## Evidence contract

`sample containers` selects one schema at session start. Version 1 remains the default
and includes a legacy assessment. Version 2 records separate scan counts, source
diagnostics and 37 memory signals. Each signal is observed, unavailable or not exposed.
Neither missing state implies zero. The [artifact guide](docs/evidence-artifact-format.md)
describes the typed projection and reader migration.

The evidence layer validates schema and lifecycle before forwarding typed events.
Input is bounded to 512 MiB per artifact, 32 MiB per record and 1,048,576 SAX nodes
per record. A sink must explicitly accept v2 through `accepts_schema_v2()`. The standalone
record parser and default sink remain v1-only. All four CLI consumers accept both versions.

- `traverse_artifact` opens a user-selected file for inspection or forecasting. Its
  parent path may contain symbolic links. The final component cannot be a symbolic link.
- `traverse_artifact_beneath` resolves a relative artifact path beneath a trusted root.
  Manifest processing opens components relative to directory descriptors with
  `O_NOFOLLOW` and rejects symbolic links throughout the path.

Callbacks are provisional until traversal succeeds. Consumers with durable side effects
must stage them until success. A later error invalidates the report. An incomplete
session can still be valid evidence. Each analyzer decides which results it can support.

## Single-artifact consumers

`inspect evidence` reports the schema version, session metadata and container observations.
Version 2 adds session-wide coverage counts by signal and separates invalid identifiers
from entries omitted at the retention limit.

`forecast evidence` groups by lowercase Docker ID alone (ADR-072 and ADR-081). Within
one sample, equal current and maximum values for one ID count once across layouts.
Conflicting values reject the artifact. The estimate uses `memory.current`, including
potentially reclaimable file cache, and requires a stable finite maximum. It does not
predict an OOM event.

## Shared manifest processing

A [version-1 manifest](docs/trend-manifest-format.md) selects up to 128 artifacts.
Sessions may use different schema versions. Each file must use one version throughout.
Both services use `evidence::load_artifact_catalog_v1_v2`. The original
`load_artifact_catalog` retains its version-1 contract.

1. The catalog pass validates selected files and records bounded observation windows
   keyed by canonical Docker ID and exact cgroup path. It orders sessions by start time
   with a path tie-breaker and rejects overlapping windows for the same identity.
2. Replay validates the files again and passes observations to the analyzer. The service
   checks session start, requested interval, incomplete state and identity windows against
   the catalog. Matching metadata cannot detect every file replacement. Schema version
   and individual sample values are outside this comparison.

A failure in either pass prevents a partial report. Under ADR-084, both default manifest
reports omit schema labels. The optional trend report identifies each session's
schema under ADR-091.

## Cross-session trends

`trends analyze` tracks separate epochs for each strict identity. A schema change alone
does not interrupt an epoch. Unavailable current memory, non-increasing capture times
or a change in maximum kind or value closes the current epoch. An absent observation
contributes to the elapsed gap when the identity returns. A gap exceeding twice the
larger adjacent sampling interval marks the epoch sparse.

The rate requires at least three observations spanning ten seconds. An unlimited or
unavailable maximum can still permit a rate. Time to a stable finite limit requires
continuous quality and positive growth for a future crossing. The analyzer bounds
active epochs and result epochs at 4,096 each. See the [trend report](docs/trend-report-format.md).

With `--signals`, the CLI calls `memoptima::trends::analyze_trend_signal_manifest`.
During replay the legacy analyzer assigns each observation to an epoch. The
signal service uses that same decision to update bounded per-epoch state.
Each gauge tracks its own contiguous window and a matched current rate.
Counter deltas use adjacent observations. A schema-1 observation can continue
the legacy trend while interrupting signal coverage. The default service
does not allocate optional signal state.

## Forecast evaluation

`forecast evaluate` fits `memory.current` at successive eligible origins using only history
available at each origin. It compares projections with actual observations in the same
epoch and session. The default horizons are 1, 5, 15 and 60 minutes. The evaluator selects
the nearest holdout within tolerance and projects to its actual capture time.
`memory.max` does not affect the evaluation.

The analyzer retains up to 256 origins per epoch, 1,024 active epochs and 4,096 result
epochs. Each horizon needs three paired origins for metrics. Early closure preserves
completed pairs. Incomplete sessions retain diagnostic rows but do not contribute to
aggregates. The [evaluation report](docs/forecast-evaluation-report-format.md) defines
the error metrics, persistence baseline, skill and exclusion rules.

## Terminal rendering safety

The CLI escapes untrusted text for display without changing stored identity or analysis.
The shared formatter escapes backslashes, control bytes, invalid UTF-8 bytes and Unicode
characters covered by the terminal policy in ADR-063. Both manifest commands return
`0` for valid reports, `1` for input or runtime errors and `2` for usage errors.

## Result contracts

The trend command presents one human-readable table. It represents successful available and
valid-but-ineligible results without claiming an OOM prediction or confirmed memory leak. A
versioned JSON result format for automation and the future dashboard is deferred to a later release
and requires a separately approved public schema before implementation.

A successful analysis with no observation epochs writes an explicit message without a table header.
Trend windows and available time-to-limit results use an operational duration presentation in whole
seconds, minutes, hours, and days, with every displayed unit rounded down; the existing
microsecond-oriented duration display remains unchanged for other CLI output.

Trend tables present evidence quality independently from time-to-limit eligibility. Quality carries
both continuous or sparse observation coverage and incomplete-session provenance. Available rates
use right-aligned signed IEC units with two decimal places; display normalization prevents a negative
zero. Unavailable rates and time-to-limit values are explicit `N/A` values with one stable status
label explaining the limiting condition.

Trend tables retain the complete cgroup path and use dynamic widths bounded below by their headers.
Identity, quality, and status text is left-aligned; numeric and duration values are right-aligned.
Columns use two spaces between them and no trailing padding after the final status field.

## Safety boundary

The platform is currently observational and advisory. It must not make host, cgroup, container, or
workload changes. Any future action executor is a separate least-privilege component requiring a
new architecture decision, explicit approval, preconditions, expiry, outcome measurement, and a
documented rollback strategy.

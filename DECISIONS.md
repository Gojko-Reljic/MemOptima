# MemOptima Architecture Decisions

This log records owner-approved decisions that affect architecture, public contracts, or product
scope. New entries must include the alternatives considered and their consequences.

## ADR-001: C++23 is the core implementation language

- **Status:** Approved
- **Decision:** MemOptima core application code uses C++23.
- **Reason:** The project requires predictable native performance, direct Linux integration, strong
  type modeling, and existing C++23 code continuity.
- **Consequence:** New core capabilities must not introduce another required runtime language without
  explicit owner approval.

## ADR-002: Modular architecture precedes parallel implementation

- **Status:** Approved
- **Decision:** Define module interfaces and dependency direction before parallel feature work.
- **Alternatives considered:** Let workstreams modify shared code directly; postpone module rules.
- **Reason:** Shared implementation changes without interfaces create merge conflicts and weaken
  responsibility boundaries.
- **Consequence:** Worktrees and parallel tasks begin only after their inputs, outputs, and ownership
  boundaries are approved.

## ADR-003: Module dependency rule

- **Status:** Approved
- **Decision:** A module may depend only on public interfaces of lower-level modules, never on their
  internal implementation details.
- **Reason:** This keeps modules replaceable and independently testable.
- **Consequence:** Internal headers, JSON traversal, filesystem adapters, and CLI formatting are not
  cross-module contracts.

## ADR-004: Contract-changing work requires owner approval

- **Status:** Approved
- **Decision:** Any change to the evidence artifact format, CLI output contract, public API, or module
  boundary requires an entry in this log and explicit owner approval before implementation.
- **Reason:** MemOptima must remain predictable for users and future integrations.
- **Consequence:** Such work is designed and reviewed before coding begins.

## ADR-005: MemOptima 2.0 is a product vision

- **Status:** Approved
- **Decision:** “MemOptima 2.0 — Predictive Memory Intelligence” names the product vision, not an
  immediate executable version change.
- **Reason:** The current release line follows semantic versioning and is at v0.6.
- **Consequence:** Releases continue incrementally until a separately approved major-version change.

## ADR-006: v0.7 includes local cross-session trend analysis

- **Status:** Approved
- **Decision:** v0.7 will add local, read-only analysis of explicitly selected evidence artifacts
  across sessions.
- **Alternatives considered:** Limit v0.7 to single-session diagnostics; immediately add anomaly or
  leak claims.
- **Reason:** Cross-session evidence is necessary for meaningful long-term trends and later advisory
  intelligence, while preserving a bounded operational scope.
- **Consequence:** v0.7 must define observation epochs, comparability diagnostics, provenance, and
  tests before interpreting long-term growth.

## ADR-007: Cross-session trend input uses an explicit manifest

- **Status:** Approved
- **Decision:** v0.7 cross-session trend analysis accepts an explicit manifest that names the local
  evidence artifacts to analyze.
- **Alternatives considered:** Repeated CLI file arguments; automatic directory scanning.
- **Reason:** A manifest is reproducible, auditable, and suitable for later backtesting and dashboard
  use without relying on filesystem discovery rules.
- **Consequence:** The manifest has to receive a versioned, bounded, documented format before the
  trend command is implemented.

## ADR-008: Use strict container identity for v0.7 observation epochs

- **Status:** Approved
- **Decision:** A v0.7 cross-session observation epoch requires the same full Docker container ID and
  cgroup path in every comparable artifact.
- **Alternatives considered:** A user-provided logical workload identity; best-effort matching by
  names, prefixes, or cgroup patterns.
- **Reason:** Strict identity prevents a redeployed or unrelated container from being presented as a
  continuous memory trend.
- **Consequence:** Identity changes end an epoch and begin a new trend. A user-provided logical
  workload identity remains a separately approved future capability.

## ADR-009: Apply fixed v0.7 resource limits to cross-session analysis

- **Status:** Approved
- **Decision:** Cross-session analysis streams evidence input and accepts at most 128 manifest
  artifacts and 4,096 active container observation epochs.
- **Alternatives considered:** No new limits; fully configurable CLI limits.
- **Reason:** Fixed initial limits keep CPU and memory overhead predictable and prevent accidental or
  hostile input from producing silently incomplete results.
- **Consequence:** Exceeding a limit produces a clear resource-limit result. Configurable limits may
  be considered later, but remain bounded by separate hard caps.

## ADR-010: Provide table and versioned JSON trend results

- **Status:** Superseded by ADR-037
- **Decision:** The v0.7 trend command provides a human-readable table by default and a versioned
  JSON result format on request.
- **Alternatives considered:** Table only; JSON only.
- **Reason:** Operators need a readable terminal report, while the future dashboard, automation, and
  external integrations need a stable machine-readable contract.
- **Consequence:** The table and JSON formats must represent the same result categories. The JSON
  schema is a public contract requiring documentation and tests before implementation.

## ADR-011: Use a single versioned JSON trend manifest

- **Status:** Approved
- **Decision:** A cross-session input manifest is one versioned JSON document with a closed schema
  and an explicit artifact list.
- **Alternatives considered:** JSON Lines; an untyped text file containing paths.
- **Reason:** A JSON document supports strict validation, a stable manifest version, and later
  provenance fields without changing the fundamental input model.
- **Consequence:** The manifest format, path semantics, and validation diagnostics must be documented
  and tested as a public contract before implementation.

## ADR-012: Restrict artifact paths to the manifest directory tree

- **Status:** Approved
- **Decision:** Artifact paths are relative to the manifest directory and may not escape its directory
  tree through absolute paths or parent traversal.
- **Alternatives considered:** Allow relative and absolute paths; require absolute paths only.
- **Reason:** A self-contained trend set is portable, reproducible, and prevents a manifest from
  selecting arbitrary local files.
- **Consequence:** Users organize a manifest and its evidence below one directory. Input validation
  rejects absolute paths and paths that resolve outside that tree.

## ADR-013: Order trend artifacts by validated session start time

- **Status:** Approved
- **Decision:** The manifest selects artifacts, while MemOptima orders them by validated session
  start time. Equal timestamps use a stable path order and duplicate artifact references are errors.
- **Alternatives considered:** Treat manifest order as analytical order; require the user to provide
  an already chronological list.
- **Reason:** Analysis must not change because a user manually reordered the same artifact list.
- **Consequence:** Sorting uses only validated evidence metadata and does not override strict epoch
  continuity rules.

## ADR-014: Fail closed when a selected artifact cannot be processed

- **Status:** Approved
- **Decision:** Trend analysis produces no report when any artifact named by the manifest is
  unavailable, unsafe, malformed, or lifecycle-invalid.
- **Alternatives considered:** Silently skip invalid artifacts; provide a partial mode immediately.
- **Reason:** A trend must represent the exact selected evidence set and must not hide an omitted time
  period behind a seemingly complete result.
- **Consequence:** Diagnostics identify the offending path and reason. A future partial mode, if
  approved, must be explicit and visibly mark every affected result as partial.

## ADR-015: Keep manifest version 1 minimal and closed

- **Status:** Approved
- **Decision:** Manifest version 1 accepts only `manifest_version`, `artifacts`, and artifact `path`.
- **Alternatives considered:** Optional artifact labels; a free-form metadata object.
- **Reason:** The manifest selects evidence and should not introduce unvalidated annotations that
  appear authoritative or affect analysis.
- **Consequence:** Unknown fields are validation errors. Later metadata requires a separately
  approved manifest version or a strictly defined contract extension.

## ADR-016: Use the `trend manifest` CLI command

- **Status:** Superseded by ADR-037
- **Decision:** The public v0.7 command is `memoptima trend manifest <FILE>`. It produces a table by
  default and JSON when requested through `--format json`.
- **Alternatives considered:** `trends manifest <FILE>`; `analyze trends <FILE>`.
- **Reason:** The singular command follows the existing `forecast evidence` and `inspect evidence`
  command style while making the manifest input explicit.
- **Consequence:** Help text, exit behavior, table output, and JSON output form part of the public
  CLI contract and require tests.

## ADR-017: Report trends per container observation epoch

- **Status:** Approved
- **Decision:** Each v0.7 trend result represents exactly one container observation epoch. A global
  summary counts statuses but does not merge separate epochs.
- **Alternatives considered:** Aggregate all epochs for one container ID; provide only a global
  summary.
- **Reason:** Separate epochs may have gaps, redeployments, or changed conditions that cannot safely
  be represented as one continuous trend.
- **Consequence:** Table output may abbreviate IDs for readability, but JSON retains the full Docker
  ID and epoch context.

## ADR-018: Trend `memory.current` only in v0.7

- **Status:** Approved
- **Decision:** v0.7 derives trends only from `memory.current`. `memory.max` supplies limit context
  and eligibility, not a separate trend.
- **Alternatives considered:** Combine current memory, swap, PSI, and cache in one trend model;
  combine current memory and PSI.
- **Reason:** The existing forecast foundation already models current memory. The other signals need
  distinct aggregation and interpretation rules before they can support reliable conclusions.
- **Consequence:** PSI, swap, and cache remain retained evidence and are candidates for v0.8
  intelligence work.

## ADR-019: Represent time gaps as explicit trend-quality signals

- **Status:** Approved
- **Decision:** A time gap does not by itself end a strict-identity observation epoch. The result
  records the largest gap, marks the trend as sparse, and prohibits a time-to-limit estimate.
- **Alternatives considered:** End an epoch at every gap; silently accept gaps as continuous data.
- **Reason:** Cross-session analysis needs to retain long-term identity while making unobserved
  intervals explicit and preventing them from supporting an unsafe limit-crossing estimate.
- **Consequence:** Non-increasing timestamps remain epoch-breaking errors. Table and JSON output must
  distinguish continuous and sparse quality.

## ADR-020: Derive sparse gaps from adjacent sampling intervals

- **Status:** Approved
- **Decision:** A gap is sparse only when it exceeds twice the larger declared sampling interval of
  its adjacent observations.
- **Alternatives considered:** One fixed duration threshold; mark every artifact boundary as sparse.
- **Reason:** The threshold follows the evidence collection contract and tolerates expected jitter
  without masking a material unobserved period.
- **Consequence:** Trend processing reads the relevant sampling interval from validated evidence and
  records the largest observed gap for every epoch.

## ADR-021: Reuse v0.6 minimum evidence for current-memory rates

- **Status:** Approved
- **Decision:** A `memory.current` rate requires at least three observations across at least ten
  seconds with strictly increasing timestamps. A time-to-limit estimate additionally requires
  continuous quality and a stable finite `memory.max`.
- **Alternatives considered:** A new five-observation, sixty-second threshold; requiring a finite
  limit for every current-memory trend.
- **Reason:** The existing minimum is tested, and current-memory behavior remains useful even when a
  container has no finite hard limit.
- **Consequence:** Sparse or unlimited epochs may report a current-memory trend, but not a
  time-to-limit estimate.

## ADR-022: Report numeric rates without v0.7 risk classification

- **Status:** Approved
- **Decision:** v0.7 reports numeric current-memory rates and evidence quality without stable,
  rising, falling, anomaly, or risk labels.
- **Alternatives considered:** Direction labels with uncalibrated thresholds; immediate risk scores.
- **Reason:** Labels and risk scores need empirical calibration and backtesting before they can make
  reliable claims.
- **Consequence:** v0.8 evaluation may introduce calibrated classifications with documented evidence
  and limitations.

## ADR-023: Retain full container identity in JSON trend results

- **Status:** Superseded by ADR-037
- **Decision:** JSON trend results include the full Docker container ID and cgroup path. Terminal
  tables abbreviate container IDs only for readability.
- **Alternatives considered:** Redact identifiers everywhere; add an identifier-redaction option in
  v0.7.
- **Reason:** Local evidence already contains these identifiers, and full values are necessary for
  auditability and reliable joins by automation or a future dashboard.
- **Consequence:** A future sharing/export feature may add explicit redaction as a separately
  approved public contract.

## ADR-024: Emit one versioned JSON trend report document

- **Status:** Superseded by ADR-037
- **Decision:** JSON output is one versioned report document containing manifest metadata, a global
  summary, and a bounded array of epoch results.
- **Alternatives considered:** JSON Lines; an unversioned array of epoch objects.
- **Reason:** One document keeps report metadata and its results atomically connected and is well
  suited to the bounded v0.7 analysis size.
- **Consequence:** The JSON schema must define a `result_version` and be documented and tested as a
  public output contract.

## ADR-025: Treat valid ineligible reports as successful CLI execution

- **Status:** Approved
- **Decision:** `trend manifest` returns `0` for every valid report, including one with no eligible
  epochs; it returns `1` for input or runtime failures and `2` for usage failures.
- **Alternatives considered:** Return non-zero when no rate is available; assign one exit code per
  result condition.
- **Reason:** Evidence ineligibility is a valid, useful diagnostic outcome rather than a command
  failure.
- **Consequence:** Scripts can distinguish successful analysis from operational failure without
  treating sparse or insufficient evidence as an error.

## ADR-026: Close an epoch for every `memory.max` change

- **Status:** Approved
- **Decision:** Every semantic `memory.max` change closes an observation epoch, including finite-to-
finite, finite-to-unlimited, and unlimited-to-finite changes.
- **Alternatives considered:** Ignore limit changes; use an arbitrary percentage threshold.
- **Reason:** A changed hard memory budget changes the operational meaning of current memory and any
  limit-crossing estimate.
- **Consequence:** The same container may appear in multiple epochs within one report, each with its
  own limit context.

## ADR-027: Handle current-memory and limit availability separately

- **Status:** Approved
- **Decision:** An unavailable `memory.current` closes an epoch. An unavailable or unlimited
  `memory.max` preserves the current-memory trend but prevents a time-to-limit estimate.
- **Alternatives considered:** Close an epoch for every unavailable metric; skip unavailable current
  memory samples and join the remaining points.
- **Reason:** The usage rate cannot cross an unknown current-memory point, while a valid usage trend
  remains informative even without a usable hard-limit context.
- **Consequence:** Results expose the unavailable limit reason and never silently omit a metric.

## ADR-028: Reject overlapping sessions for one strict identity

- **Status:** Approved
- **Decision:** A manifest is rejected when selected evidence sessions overlap for the same full
  Docker container ID and cgroup path.
- **Alternatives considered:** Deduplicate equal timestamps; merge all concurrent samples.
- **Reason:** Concurrent evidence can contain duplicate or conflicting measurements, and selecting an
  authoritative point without an explicit rule would compromise the trend.
- **Consequence:** Users select a non-overlapping artifact set. MemOptima reports the conflicting
  sessions rather than producing an ambiguous trend.

## ADR-029: Represent absent containers as explicit observation gaps

- **Status:** Approved
- **Decision:** An absent container in a selected session is an explicit observation gap. If the same
  strict identity reappears later, it remains in the epoch and the gap contributes to sparse quality.
- **Alternatives considered:** End an epoch at every absence; silently ignore absences.
- **Reason:** A partial scan or a temporary absence is not necessarily a new workload, but it must
  never appear as uninterrupted observation.
- **Consequence:** Sparse epochs cannot produce time-to-limit estimates, and output exposes their
  evidence quality.

## ADR-030: Separate safe manifest loading from pure manifest parsing

- **Status:** Approved
- **Decision:** A filesystem adapter safely loads one manifest file, then a pure parser and validator
  converts its JSON text and source directory into a typed `TrendManifest` model.
- **Alternatives considered:** One combined file-reading parser; CLI-owned manifest parsing.
- **Reason:** Separating I/O from validation keeps the parser independently testable and prevents CLI
  code from becoming the owner of domain input rules.
- **Consequence:** The loader and parser have distinct error contracts, while future trend services
  consume the typed model without reparsing JSON.

## ADR-031: Preserve physical line-termination metadata for bounded manifest loading

- **Status:** Approved
- **Decision:** `EvidenceInputReader` exposes whether its most recently returned physical line ended
  with a newline byte. The trend manifest loader uses this metadata to enforce its aggregate byte
  limit while reading the already-opened descriptor.
- **Alternatives considered:** Count every returned line as newline-terminated; depend only on a
  pathname `file_size` check; replace the existing reader API with a new line-result type.
- **Reason:** Exact delimiter information prevents a file that grows during reading from bypassing
  the bounded loader while retaining valid manifests that occupy exactly the configured limit with
  no final newline.
- **Consequence:** Existing `next_line()` callers remain source-compatible. Consumers that need
  physical-byte accounting can use the additional read-only metadata.

## ADR-032: Stream artifacts through a bounded session catalog

- **Status:** Approved
- **Decision:** The trend session catalog retains ordered session metadata and one first/last
  observation window per strict container identity. It preserves incomplete-artifact status but does
  not retain every sample. A later analyzer rereads the validated, ordered artifacts through the
  streaming input path.
- **Alternatives considered:** Retain every sample in memory; create a temporary local spool file.
- **Reason:** The catalog must sort artifacts and reject ambiguous overlap without making memory
  consumption proportional to all JSONL input. Incomplete artifacts can still provide observed data
  when their status remains explicit.
- **Consequence:** The catalog is a reusable public `trends` interface. It limits each artifact to
  4,096 distinct container observation windows and leaves numeric trend calculation to the next
  streaming layer.

## ADR-033: Add an internal typed streaming evidence projection for trends

- **Status:** Approved
- **Decision:** v0.7 trends consume a minimal typed projection of validated schema-v1 evidence through
  explicit start, sample, and end callbacks. It includes parsed timestamps, normalized full Docker
  IDs, cgroup paths, `memory.current`, and the finite, unlimited, or unavailable state of
  `memory.max`. The adapter remains internal and is layered over the existing validator.
- **Alternatives considered:** Let every trend consumer parse canonical JSON; replace all existing
  evidence consumers in one migration; construct a separate trend validator.
- **Reason:** A typed projection removes JSON knowledge from trends while preserving bounded streaming
  behavior and avoiding a broad regression risk for stable v0.6 consumers.
- **Consequence:** The catalog is migrated first. Forecast and inspection may migrate separately after
  equivalent behavior is tested. PSI, swap, cache, assessment, and diagnostic details remain outside
  the v0.7 projection.

## ADR-034: Define a session-aware streaming trend analyzer

- **Status:** Approved
- **Decision:** v0.7 trend analysis is split into a pure, session-aware domain analyzer and an
  internal replay adapter. The adapter rereads cataloged evidence artifacts through the typed
  projection and supplies explicit session, sample, observation, and end events. The analyzer has
  no filesystem, JSON, Docker, or CLI dependency.
- **Observation model:** Session and sample events provide capture time and declared sampling
  interval. Every container observation carries a full Docker container ID, cgroup path, optional
  `memory.current`, and an explicit `memory.max` state: finite, unlimited, or unavailable. Missing
  current memory closes an epoch; unlimited or unavailable maximum preserves a usage trend but
  prevents a time-to-limit estimate.
- **Result model:** Each epoch has explicit evidence quality, rate status, and time-to-limit status.
  A rate is available only with at least three observations spanning at least ten seconds. It is
  calculated with ordinary least-squares linear regression across all eligible observations, using
  time offsets from the first observation. A time-to-limit estimate uses the latest observed current
  memory and that regression rate, is expressed as whole milliseconds rounded down, and additionally
  requires continuous evidence, a stable finite maximum, and positive growth. Reaching or exceeding
  the maximum is reported explicitly, not as a future estimate. Available durations use unsigned
  64-bit milliseconds; a non-finite or out-of-range duration reports an explicit status instead.
- **Continuity:** At each sample boundary, a container absent from that sample is an observation
  gap. A gap exceeding twice the larger adjacent declared interval makes the epoch sparse. A
  semantic maximum change closes an epoch. A non-increasing timestamp closes an epoch with an
  explicit continuity-break reason; input order is never sorted or silently repaired.
  When current memory is available, the observation with the non-increasing timestamp starts the
  next epoch, even if its maximum has also changed. An incomplete session marks every epoch to
  which it contributed an observation with available current memory, including epochs closed
  before the end of the session.
- **Status precedence:** A time-to-limit result reports one primary status in this order:
  already-at-or-above maximum, unlimited maximum, unavailable maximum, sparse evidence, unavailable
  rate, non-positive growth, duration out of range, then available. Quality and maximum context
  remain separate result fields, so lower-priority facts are not hidden.
- **Public API:** The public `trends` contract exposes plain aggregate input and result structures,
  strong C++ time and integer types, and one stateful `TrendAnalyzer`. It accepts ordered session,
  sample, observation, and session-end events through `std::expected`-returning methods, then
  returns one bounded and deterministically sorted `TrendAnalysis` from `finish()`. Event-order,
  duplicate-observation, noncanonical-metric, and resource-limit failures are errors; valid but
  ineligible evidence remains a result with explicit status fields. An analyzer instance is single
  use after a successful `finish()`. The analyzer accepts up to 4,096 distinct strict identities
  per sample, including observations with unavailable current memory. At capacity, an otherwise valid
  observation returns `duplicate_observation` for an existing identity and `resource_limit_exceeded`
  for a new identity. This bounds the state required for duplicate detection and sample membership.
  The analyzer accepts up to 4,096 active epochs and 4,096 total epochs, counting both active and
  closed epochs toward the total. `observe()` rejects an observation that would exceed either
  bound before changing sample membership or epoch state.
- **Alternatives considered:** A batch analyzer that owns file I/O; a flat observation-only API;
  endpoint-only rates; optional values without status reasons; sorting non-monotonic evidence.
  For sample membership, relying on the replay adapter alone would leave direct API calls unbounded.
- **Reason:** The design retains bounded streaming behavior while making analytical policy pure,
  deterministic, testable, explainable, and reusable by the future CLI, JSON report, and dashboard.
- **Consequence:** The next implementation introduces the specified public trend-result contract and
  pure analyzer tests before adding the `trend manifest` application use case or CLI presentation.

## ADR-035: Add an atomic validated trend replay service

- **Status:** Approved
- **Decision:** The public `trends` module adds one application service in
  `trend_analysis_service.hpp`:

  ```cpp
  [[nodiscard]] std::expected<TrendAnalysis, TrendAnalysisError>
  analyze_trend_manifest(const TrendManifest &manifest);
  ```

  The service first creates a bounded `TrendEvidenceCatalog`, then replays its ordered artifact
  paths through the internal typed evidence reader into one `TrendAnalyzer`. It returns either one
  complete `TrendAnalysis` or one `TrendAnalysisError`; it never exposes a partial result.
- **Replay contract:** For each cataloged artifact, replay maps the typed session start to
  `begin_session`, every typed sample to `begin_sample`, zero or more `observe` calls, and
  `end_sample`, then invokes `end_session` only after the artifact traversal succeeds. The replay
  traversal result supplies the `incomplete` value to `end_session`, so a valid artifact without an
  end record remains analytically explicit rather than being rejected or silently treated as
  complete.
- **Replay validation:** After an artifact is streamed and before its analyzer session is closed or
  any result is returned, replay compares its catalog-relevant metadata with the corresponding
  first-pass catalog entry: session start time, declared sampling interval, incomplete status, and
  the minimum/maximum captured timestamp windows for every strict container identity. Any difference
  is `evidence_replay_failed`. The service does not add a content hash in v0.7; the comparison
  protects the ordering and overlap facts established by cataloging while leaving valid replayed
  measurements as the analyzer input.
- **Error contract:** `TrendAnalysisError` has exactly three categories: `catalog_failed`,
  `evidence_replay_failed`, and `analyzer_failed`. It carries optional artifact context and an
  English diagnostic detail. Catalog errors are mapped to `catalog_failed`; typed-reader failures
  and catalog/replay mismatches are mapped to `evidence_replay_failed`; rejected analyzer events or
  finalization are mapped to `analyzer_failed`.
- **Alternatives considered:** Put cataloging and replay directly in the CLI; expose the internal
  typed reader publicly; retain all evidence samples between cataloging and analysis; accept replay
  metadata changes; add a whole-artifact cryptographic hash in v0.7.
- **Reason:** A small application boundary lets the future CLI, JSON report, dashboard, and API
  share one validated orchestration path without giving them access to internal evidence parsing.
  Revalidating catalog-defining metadata makes the two-pass streaming design auditable without
  making memory proportional to all selected evidence.
- **Consequence:** The later CLI calls this service and remains a presentation layer. Tests cover
  successful multi-artifact replay, each error category, incomplete artifacts, and detection of a
  catalog/replay metadata mismatch. v0.7 still does not claim an OOM prediction, a confirmed memory
  leak, or a safe automatic action.

## ADR-036: Name catalog observation windows by temporal bounds

- **Status:** Approved
- **Decision:** In the next C++ implementation change, replace the public
  `TrendContainerObservationWindow` members `first_captured_at_utc` and `last_captured_at_utc` with
  `minimum_captured_at_utc` and `maximum_captured_at_utc`. Until that change is merged, the existing
  member names remain the current API.
- **Reason:** The catalog calculates the minimum and maximum capture timestamps across every sample
  for one strict identity. The previous names could be read as first and last timestamps in artifact
  input order, which is a different contract and would weaken the meaning of overlap and replay
  validation.
- **Alternatives considered:** Retain the old names and document their nonliteral meaning; store
  both input-order and temporal-bound timestamps.
- **Consequence:** The next C++ change makes the public v0.7 API semantically precise before
  release. Catalog implementation, tests, and later replay comparison will use the renamed members.
  The change preserves runtime behavior but requires source updates for callers of this pre-release
  C++ API.

## ADR-037: Provide human-first trend analysis table output in v0.7

- **Status:** Approved
- **Supersession:** This decision supersedes ADR-010, ADR-016, ADR-023, and ADR-024. It also
  supersedes only the command- and output-format portions of ADR-017, ADR-019, and ADR-025; their
  per-epoch, evidence-quality, and successful-ineligible-result policies remain approved.
- **Decision:** v0.7 exposes validated trend analysis through the command
  `memoptima trends analyze <MANIFEST>`. The command calls the public
  `analyze_trend_manifest` application service and writes one stable, human-readable table to
  standard output. The table has one row per trend epoch and semantically exposes a Docker
  identifier, cgroup path, epoch index, observation count, evidence quality, growth rate when
  available, time-to-limit when available, and an explicit status. It does not present a trend
  result as an OOM prediction, a confirmed memory leak, or a safe automatic action.
- **Identifier presentation:** The table displays the complete cgroup path and a Docker ID prefix
  of at least twelve characters. The formatter extends prefixes as needed to distinguish Docker
  IDs in one result. A cgroup path distinguishes strict identities that share a Docker ID. Epoch
  indices are local to a strict identity rather than globally unique. The table remains an
  operational summary rather than a full identity-inspection view.
- **Table layout:** The table columns, in order, are `CONTAINER ID`, `CGROUP PATH`, `EPOCH`,
  `SAMPLES`, `WINDOW`, `QUALITY`, `RATE`, `TIME TO LIMIT`, and `STATUS`. Container identity,
  quality, and status columns are left-aligned. Epoch, sample, duration, rate, and time-to-limit
  columns are right-aligned. Each column width is at least the width of its header and otherwise
  expands to the longest value in the result. Columns are separated by exactly two spaces; `STATUS`
  is the final column and has no trailing padding before the newline. The formatter preserves the
  deterministic epoch order supplied by `TrendAnalysis`.
- **Availability presentation:** A valid analysis with ineligible epochs is successful. Unavailable
  rate or time-to-limit values are represented by explicit status text and a non-numeric table
  value, not by a fabricated zero or an omitted row. Evidence quality and result availability stay
  distinct so that sparse or incomplete evidence remains visible.
- **Quality presentation:** `QUALITY` is one of `continuous`, `sparse`,
  `continuous (incomplete)`, or `sparse (incomplete)`. Incomplete evidence is therefore visible
  without changing the independently reported time-to-limit status.
- **Rate presentation:** An available rate uses dynamic IEC units, two decimal places, and an
  explicit sign, for example `+1.25 MiB/s` or `-512.00 KiB/s`. The `RATE` column is right-aligned.
  A value that rounds to zero in its displayed unit is normalized to a positive sign, so output
  never presents `-0.00 B/s`. An unavailable rate is `N/A`.
- **Status presentation:** `STATUS` is `available`, `insufficient observations`,
  `insufficient observation window`, `sparse evidence`, `non-positive growth`,
  `unlimited memory.max`, `unavailable memory.max`, `at or above memory.max`, or
  `estimate out of range`. The first two unavailable statuses derive from rate eligibility; the
  remaining statuses derive from time-to-limit eligibility. An unavailable `TIME TO LIMIT` is
  `N/A`.
- **Empty analysis presentation:** A successful analysis with no container observation epochs
  writes `No container observation epochs found in manifest.` followed by a newline, without a
  table header, and returns `0`.
- **Operational duration presentation:** The table uses a shared CLI formatter that accepts a
  millisecond duration. Durations under one second are `< 1s`; durations under one minute are whole
  seconds; durations under one hour are `Xm YYs`; durations under one day are `Xh YYm`; and longer
  durations are `Xd YYh`. Every displayed unit is rounded down, never to the nearest unit or up.
  The formatter does not change the existing microsecond-oriented duration formatter used by other
  CLI output.
- **Exit contract:** The command returns `0` after a successful analysis, including analyses that
  contain unavailable results; `1` for manifest loading or parsing, `catalog_failed`,
  `evidence_replay_failed`, `analyzer_failed`, or failure to write the table to standard output;
  and `2` for invalid command syntax or arguments. Successful tables are written only to standard
  output. Diagnostics and usage errors are written only to standard error.
- **Deferred machine contract:** v0.7 does not provide a JSON flag, a report file, or a
  machine-readable trend-output schema. A versioned JSON report is reconsidered in v0.8 after PSI,
  swap, cache, and intelligence-layer requirements define the complete reporting model.
- **Alternatives considered:** Deliver a table and a versioned JSON schema together; expose JSON
  only; keep the service internal until v0.8; show full Docker IDs in every table row; silently
  omit ineligible epochs.
- **Reason:** A table completes the user-facing evidence-to-analysis workflow for incident response
  while avoiding a premature machine-readable compatibility promise. Explicit statuses protect
  operators from overinterpreting limited evidence, and adaptive prefixes preserve container
  identity without routinely making the table impractically wide.
- **Consequence:** The CLI remains a presentation layer over the public trends service. The
  implementation requires formatter and command integration tests for successful analyses,
  unavailable results, same-Docker-ID distinct-cgroup identities, diagnostics, and all three
  exit-code classes, including every public trend-service error category, failed table output,
  empty analysis output, and every operational duration boundary and rounding transition. Any later
  JSON schema requires a separate approved decision. Formatter tests cover every quality and status
  label, dynamic rate units, negative-zero normalization, unavailable values, column alignment,
  dynamic column widths, and absent trailing padding.

## ADR-038: Release the approved cross-session trend capability as version 0.7.0

- **Status:** Approved
- **Decision:** MemOptima's next public release is version `0.7.0`. The CMake project version remains
  the single source of truth and therefore changes the generated application version used by
  `memoptima --version` and by newly written evidence artifacts. The evidence schema version remains
  `1`.
- **Alternatives considered:** Keep the public version at `0.6.0` until v0.8; publish the trends
  capability as a patch release; introduce a separate version source for evidence artifacts.
- **Reason:** v0.7 adds the owner-approved cross-session trend module and public
  `memoptima trends analyze <MANIFEST>` command. A minor version communicates this additive,
  backward-compatible product capability while preserving one auditable build-version source.
- **Consequence:** Release preparation updates the CMake version to `0.7.0`, extends the release
  verification to cover the trends command under Valgrind, and records the actual validation results
  in a v0.7.0 verification document. Existing schema-v1 artifacts remain valid; new sampling
  artifacts report application version `0.7.0` without changing their schema.

## ADR-039: Preserve evidence availability, bounded consumption, and path containment

- **Status:** Approved
- **Decision:** A forecast result may expose a numeric growth rate and estimated time to
  `memory.max` only when its final status is `available`. If any later observation makes the
  container unavailable, the result retains the explicit unavailable status and clears both numeric
  values. Evidence readers accept at most 512 MiB in total, matching the existing maximum size of
  an artifact MemOptima can produce. Trend artifact paths remain relative to and contained within
  the manifest directory, but are opened descriptor-relative one path component at a time with
  `openat` and `O_NOFOLLOW`; containment is therefore enforced at open time rather than only by a
  prior pathname check.
- **Alternatives considered:** Retain calculated forecast values beside an unavailable final
  status; impose a smaller reader-only evidence limit; retain canonical-path validation followed by
  ordinary pathname opening.
- **Reason:** A stale estimate beside unavailable evidence can mislead an operator. Matching the
  reader limit to the output limit preserves round-trip compatibility while bounding resource use.
  Descriptor-relative traversal removes the race in which an intermediate directory changes after
  validation but before a selected artifact is opened.
- **Consequence:** The forecast table output never presents an estimate for an unavailable result.
  Validation tracks aggregate physical input bytes as well as individual record size. Trend input
  requires Linux descriptor-based traversal and receives regression tests for late metric loss,
  aggregate input limits, and intermediate-path replacement.

## ADR-040: Reject NUL bytes in trend artifact paths

- **Status:** Approved
- **Decision:** Manifest version 1 rejects an artifact `path` containing a NUL byte. The internal
  descriptor-relative evidence opener independently rejects a NUL byte in every path component
  before calling a filesystem API.
- **Alternatives considered:** Rely only on lexical manifest validation; rely only on the internal
  opener; permit NUL bytes and rely on platform pathname behavior.
- **Reason:** JSON strings can represent a NUL byte, while POSIX path APIs interpret NUL as a
  terminator. Rejecting it at the public input boundary and again immediately before `openat`
  ensures validation and filesystem traversal operate on the same path representation.
- **Consequence:** A manifest with `\u0000` in an artifact path is invalid. Regression tests cover
  both manifest parsing and the internal descriptor-relative boundary. The evidence schema and
  valid manifest paths remain unchanged.

## ADR-041: Require a non-symbolic manifest directory path

- **Status:** Approved
- **Decision:** `load_trend_manifest` rejects a manifest path whose original directory component
  sequence contains a symbolic link, before lexical normalization can hide it. `parse_trend_manifest`
  remains a pure parser and retains no filesystem resolution responsibility.
- **Alternatives considered:** Resolve the supplied directory in the parser; accept a symbolic
  directory path in the loader and resolve it before descriptor-relative artifact traversal.
- **Reason:** The parser is intentionally independent of filesystem state under ADR-030. Allowing
  the loader to resolve a symbolic directory while a directly parsed manifest later fails the
  descriptor-relative traversal produces inconsistent behavior for one manifest location.
- **Consequence:** Operators must invoke the trend command through a physical, non-symbolic path to
  the manifest directory. Ordinary relative paths such as `manifest.json` and `./manifest.json`
  remain valid. Artifact traversal continues to reject symbolic links at every component, and the
  parser remains independently testable without filesystem I/O.

## ADR-042: Evaluate forecast accuracy with bounded temporal holdouts in v0.8

- **Status:** Approved
- **Decision:** v0.8 adds the public command
  `memoptima forecast evaluate <MANIFEST>`. It evaluates forecasted `memory.current` against a
  later, actually observed `memory.current` for each strict container identity
  (`container_id`, `cgroup_path`). The evaluator uses a temporal holdout: it computes a forecast
  from observations available before a selected later observation, never from future observations.
  Existing `memoptima forecast evidence <FILE>` behavior remains unchanged.
- **Metrics:** The human-readable report provides eligible and evaluated forecast counts, coverage
  (`evaluated / eligible`), mean absolute error (MAE), mean signed error (bias), and explicit
  status counts. It also provides one row per evaluated or ineligible container epoch. MAE and bias
  include only evaluated rows. v0.8 does not make percentage error a primary metric.
- **Eligibility:** An eligible row has a continuous historical usage epoch, available
  `memory.current` values, strictly increasing timestamps, and the existing minimum observation and
  duration requirements. A row is evaluated only when that eligible history has a later observation
  of the same strict identity with available `memory.current`. Therefore coverage can honestly
  report an eligible forecast that lacks a usable holdout. `memory.max` is not an eligibility
  requirement because the evaluation measures predicted memory usage, not time to a memory limit.
  A non-applicable, unavailable, or changing `memory.max` must remain visible where relevant but
  must not discard an otherwise valid usage evaluation. Non-positive growth is valid for usage
  evaluation and is not an unavailable condition.
- **Holdout selection:** Each usage epoch produces at most one row. The evaluator selects the first
  instant at which the historical observations satisfy eligibility, then uses the immediately next
  observation as its holdout. If that next observation is unavailable or absent because the epoch
  ends, the row remains eligible with `holdout_observation_unavailable`. The evaluator does not
  select the final available observation as a holdout by default, because that would make coverage
  trivially approach 100 percent and hide trace-ending limitations.
- **Usage continuity:** Evaluation uses its own usage-continuity policy rather than the trend
  module's time-to-limit continuity policy. A strict identity, available `memory.current`, and
  strictly increasing timestamps are required. A `memory.max` change, unavailable maximum, or
  unlimited maximum does not break usage continuity. A required missing container observation or
  unavailable historical `memory.current` does break it.
- **Result contract:** Each row exposes the strict identity, local usage-epoch index, historical
  start and end timestamps, optional holdout timestamp, historical observation count and window,
  stable status, and—only when evaluated—predicted and actual current-memory values plus signed and
  absolute error. The report summary exposes row, eligible, evaluated, and incomplete-exclusion
  counts; per-status counts; optional coverage; optional MAE; optional bias; and the rows. Numeric
  calculations retain `double` precision; presentation performs rounding. A negative linear
  projection is clamped to `0 B` before it becomes a predicted value or contributes to an error
  metric.
- **Row statuses:** The stable row statuses are `evaluated`, `excluded_incomplete_session`,
  `insufficient_observations`, `insufficient_observation_window`,
  `container_not_observed_continuously`, `historical_current_memory_unavailable`,
  `non_increasing_timestamps`, `holdout_observation_unavailable`, and
  `numeric_result_unavailable`. Only `evaluated` rows contribute to MAE and bias. Eligible rows
  exclude incomplete-session rows, even when their history would otherwise be sufficient.
- **Incomplete evidence:** A row affected by an incomplete sampling session remains visible with an
  explicit status, but is excluded from eligible and evaluated counts, coverage, MAE, and bias.
- **Resource and output contract:** Evaluation reuses the validated manifest and evidence-reader
  boundaries: no more than 128 artifacts, aggregate bounded evidence input, safe descriptor-relative
  opening, and at most 4,096 result rows. It streams evidence and retains only bounded per-identity
  evaluation state. A resource-limit failure returns no partial report. v0.8 provides a stable
  human-readable table only; a machine-readable, versioned report is deferred to a later approved
  decision.
- **Application service:** The public
  `evaluate_forecast_manifest(const trends::TrendManifest &)` service first creates the existing
  validated trend evidence catalog, then replays every cataloged artifact through the public
  root-relative evidence stream into one evaluator. It compares replay metadata against the catalog
  before closing each evaluator session and returns either one complete report or one categorized
  error: `catalog_failed`, `evidence_replay_failed`, or `analyzer_failed`.
- **Human-readable output:** v0.8 presents an evaluation through a summary followed by one
  dynamically sized table. The summary shows eligible forecasts, evaluated forecasts, coverage,
  MAE, bias, incomplete exclusions, and nonzero status counts. The table columns are `CONTAINER ID`,
  `CGROUP PATH`, `EPOCH`, `HISTORY`, `WINDOW`, `FORECAST AT`, `HOLDOUT AT`, `PREDICTED`, `ACTUAL`,
  `ERROR`, and `STATUS`. Full cgroup paths and canonical UTC timestamps preserve local auditability.
  Numeric byte values use IEC units and two decimal places; row error is signed
  (`predicted - actual`), while MAE remains an absolute summary metric. Values unavailable for a row
  are `N/A`. Numeric and duration columns are right-aligned, identity, timestamp, and status columns
  are left-aligned, and the final column has no trailing padding. A valid evaluation with no rows
  writes `No forecast evaluation epochs found in manifest.` and succeeds without a table or summary.
- **CLI and exit contract:** The public command is `memoptima forecast evaluate <MANIFEST>`.
  Existing `memoptima forecast evidence <FILE>` behavior remains unchanged. Successful evaluation,
  including an empty valid result, returns `0` and writes only to standard output. Manifest loading,
  cataloging, replay, analyzer, formatting, or standard-output write failures return `1` and write
  diagnostics only to standard error. Invalid command syntax returns `2`, with usage output on
  standard error.
- **Non-goals:** v0.8 does not evaluate time-to-limit accuracy, predict OOM, diagnose a confirmed
  memory leak, classify an anomaly as a defect, or make an automatic change.
- **Alternatives considered:** Evaluate every possible forecast point; include future observations
  in fitting; select the final eligible forecast in an epoch; require a stable finite `memory.max`;
  require positive growth; retain negative linear projections; include incomplete sessions in
  aggregate metrics; publish JSON output together with the first evaluation command; evaluate
  time-to-limit accuracy in the same release.
- **Reason:** A bounded temporal holdout measures the forecast under the same information boundary
  that applies in operation. It supplies auditable accuracy evidence before higher-level advisory
  features rely on forecast results, while preserving the existing evidence and CLI contracts.
- **Consequence:** The first v0.8 implementation introduces a public evaluation-result contract,
  an atomic manifest application service, deterministic fixtures for available and unavailable
  cases, a human-first CLI formatter, and documentation that distinguishes forecast evaluation from
  OOM prediction and leak diagnosis.

## ADR-043: Expose validated evidence streaming as a lower-level module

- **Status:** Approved
- **Decision:** The public `memoptima::evidence` module exposes a typed, read-only schema-v1
  artifact stream through `ArtifactSink` and `traverse_artifact_beneath(root, relative_path, sink)`.
  The stream projects validated session-start, sample, and session-end records; container
  observations retain a full Docker ID, cgroup path, optional `memory.current`, and memory-maximum
  context. Session-start and sample events retain both typed timestamps and their canonical schema-v1
  UTC strings, so higher layers can validate a replay without depending on private timestamp
  formatting. The module exposes neutral evidence outcome and traversal-error types rather than
  public dependencies on sampling implementation types.
- **Safety boundary:** The public traversal intentionally accepts only a trusted root and a relative
  artifact path. It retains existing descriptor-relative traversal, `O_NOFOLLOW`, schema and
  lifecycle validation, and reader resource limits. It does not expose a public arbitrary-path
  traversal operation.
- **Dependency direction:** `trends` and `forecast_evaluation` consume this public lower-level
  interface. They must not include private typed-reader, JSON, or filesystem implementation
  headers. The existing private reader remains the implementation behind the public projection.
- **Alternatives considered:** Let forecast evaluation include the private typed reader; duplicate
  evidence parsing for evaluation; expose an unrestricted arbitrary-path reader; make evidence
  depend publicly on sampling outcome types.
- **Reason:** One validated streaming contract avoids duplicating safety-sensitive evidence parsing
  while preserving the project's requirement that modules depend only on public lower-level
  interfaces.
- **Consequence:** The existing trend catalog and replay use the public evidence stream without a
  behavior change. Public-contract regression tests cover valid projection and existing trend tests
  continue to cover cataloging, replay, and symbolic-link protections.

## ADR-044: Release forecast evaluation as version 0.8.0

- **Status:** Approved
- **Decision:** MemOptima's next public release is version `0.8.0`. The CMake project version
  remains the single source of truth and therefore changes the generated application version used by
  `memoptima --version` and by newly written evidence artifacts. The evidence schema version remains
  `1` and existing schema-version-1 artifacts remain valid.
- **Alternatives considered:** Keep the public version at `0.7.0` until advisory intelligence is
  added; publish forecast evaluation as a patch release; introduce a separate version source for
  evidence artifacts.
- **Reason:** `memoptima forecast evaluate <MANIFEST>` is an additive, backward-compatible public
  capability with a documented report contract and new evidence-based accuracy metrics. A minor
  version communicates that product expansion while retaining one auditable build-version source.
- **Consequence:** Release preparation changes the CMake version to `0.8.0`, installs the v0.8 scope
  and forecast-evaluation report documentation, and verifies the exact executable and installed
  version through the existing version and installation tests. New sampling artifacts report
  application version `0.8.0` without changing their schema.

## ADR-045: Render artifact-derived terminal text safely and clarify stream finality

- **Status:** Approved
- **Decision:** v0.9 adds one internal CLI formatting function for artifact-derived table cells. It
  renders a literal backslash as `\\`, newline as `\n`, carriage return as `\r`, tab as `\t`, and
  every other ASCII control byte, including ESC and DEL, as uppercase `\xHH`. The transformation is
  display-only: original cgroup paths remain unchanged for parsing, identity comparison, and
  analysis. The rule applies only to `CGROUP PATH` cells emitted by `memoptima trends analyze` and
  `memoptima forecast evaluate`; container IDs, headers, and internal statuses are not artifact text
  requiring this transformation.
- **ArtifactSink contract:** `consume` callbacks receive validated but provisional events. A later
  validation or I/O failure can make traversal fail after callbacks have already run. The evidence
  module does not roll back callback effects, so durable or external consumers must stage effects
  until `traverse_artifact_beneath` returns successfully.
- **Alternatives considered:** Reject every artifact containing a control byte; escape every CLI
  table cell; expose a public generic escaping API; leave literal backslashes unescaped; promise
  transactional callbacks or buffer every artifact before delivery.
- **Reason:** Evidence fields are local input, not terminal commands. Visible escaping prevents an
  artifact-controlled path from changing terminal layout or issuing terminal control sequences while
  retaining auditability. A callback-finality contract prevents future consumers from incorrectly
  treating a partial traversal as a committed artifact.
- **Consequence:** Ordinary printable paths retain their existing output. The two affected
  formatters share one internal implementation and receive regression tests. The public evidence
  header and architecture documentation state the provisional-callback rule without adding a new
  runtime API or changing the evidence schema.

## ADR-046: Release terminal and stream hardening as version 0.9.0

- **Status:** Approved
- **Decision:** MemOptima's next public release is version `0.9.0`. The CMake project version
  remains the single source of truth for `memoptima --version` and for the application version
  written into newly sampled evidence artifacts. The evidence schema version remains `1`, and
  existing schema-version-1 artifacts remain valid.
- **Alternatives considered:** Keep the public version at `0.8.0` because v0.9 adds no monitoring
  feature; publish a patch release; add a separate version source for evidence artifacts.
- **Reason:** v0.9 changes two production contracts: terminal rendering of artifact-derived cgroup
  paths and the documented finality of public evidence-stream callbacks. A minor release makes
  those safety-relevant contracts visible while preserving one auditable build-version source.
- **Consequence:** Release preparation changes the CMake version to `0.9.0`, installs the v0.9
  scope document, and verifies the exact executable and installed version through the existing
  version and installation tests. Newly sampled artifacts report application version `0.9.0`
  without changing their schema.

## ADR-047: Harden untrusted evidence text at validation and terminal boundaries

- **Status:** Approved
- **Decision:** Version 0.9.1 will preserve evidence schema version 1 while treating
  artifact-derived text as untrusted at every terminal-rendering boundary. The schema validator will
  require every container ID to contain exactly 64 hexadecimal ASCII characters, matching the Docker
  container-ID parser, and every application version to contain from 1 through 64 printable ASCII
  bytes (0x20 through 0x7E). Values outside those contracts will be rejected as invalid
  schema-version-1 artifact content.
- **Display rule:** One internal CLI display function will render untrusted bytes safely in standard
  output and standard error. It will escape literal backslashes, C0 controls, DEL, C1 controls,
  bidi controls (U+061C, U+200E–U+200F, U+202A–U+202E, and U+2066–U+2069), zero-width controls
  (U+200B–U+200D, U+2060, and U+FEFF), and line or paragraph separators (U+2028 and U+2029).
  Invalid UTF-8 bytes and unlisted C0 controls will use uppercase \xHH notation; the listed
  decoded Unicode controls will use uppercase \u{...} notation. Newline, carriage return, tab,
  and a literal backslash retain the unambiguous \n, \r, \t, and \\ forms. Other valid,
  printable Unicode remains unchanged.
- **Coverage:** The display rule applies to artifact-derived text, manifest-derived paths,
  command-line paths repeated in output, filesystem or errno diagnostics that can contain such
  paths, and live cgroup-directory warnings. It covers all standard-output and standard-error
  paths used by inspect evidence, forecast evidence, trends analyze, and forecast evaluate.
- **Compatibility:** The validation tightening intentionally rejects malformed artifacts that were
  previously accepted. MemOptima's own writers already emit lowercase 64-character Docker IDs and
  version values compatible with the new grammar. The patch release is justified as a
  security-boundary correction; it does not change the evidence schema number.
- **Verification:** One end-to-end terminal-safety test will exercise every artifact-reading command
  with a poisoned artifact and manifest. It will prove that no listed raw control byte or decoded
  Unicode control reaches either standard output or standard error.
- **Alternatives considered:** Leave validation permissive and escape only individual table cells;
  reject every non-ASCII value; introduce a public trusted-text type immediately; preserve
  acceptance of invalid IDs; delay all validation changes to v0.10.
- **Reason:** v0.9.0 safely renders cgroup paths in two tables but does not cover artifact-derived
  IDs, application versions, paths, or diagnostics in other artifact-facing commands. Requiring
  valid identifiers at the shared schema boundary and rendering text safely at the shared
  presentation boundary prevents a future formatter from silently restoring terminal-control
  exposure.
- **Consequence:** v0.9.1 will have a deliberately broader output contract than v0.9.0 and requires
  exact regression tests. Duplicate JSON-key rejection is not part of this patch because it needs a
  separately designed parser policy; it is required planning work for v0.10 before Intelligence
  features.

## ADR-048: Evaluate shared memory-current forecasts at bounded fixed horizons

- **Status:** Approved
- **Decision:** v0.10 evaluates the shared `memory.current` forecast primitive at fixed CLI
  horizons `1m`, `5m`, `15m`, and `1h`. Internally, the evaluator receives horizons as a span of
  millisecond durations; the CLI supplies `60000`, `300000`, `900000`, and `3600000`. A future CLI
  horizon option can therefore reuse the methodology without changing the analyzer contract.
- **Shared model boundary:** A lower-level public forecast interface will fit a memory-current model
  from prior observations and project it at an explicit elapsed duration. `forecast evidence`
  derives its memory-max crossing estimate from that primitive, `trends` derives its rate and limit
  context from it, and forecast evaluation invokes the same primitive. The evaluator will not keep
  a competing private regression implementation. The model uses only observations available at the
  origin. Its projection is clamped to zero, rounded to the nearest whole byte, and rejected with
  `numeric_result_unavailable` when it is non-finite or cannot safely be represented as an unsigned
  64-bit byte count.
- **Holdout selection:** A possible origin is an observation after which the session-local epoch
  has at least three usable observations spanning at least ten seconds. The same retained origins
  apply to every horizon. For each horizon, the evaluator chooses an observation in the same
  session-local epoch nearest to the target time. It is eligible only when its actual elapsed time
  differs from the horizon by at most `min(declared_sampling_interval / 2, horizon / 10)`. The
  model projects at that actual elapsed time rather than at the nominal horizon. A horizon below
  the declared sampling interval receives `horizon_below_sampling_interval`; an incomplete source
  session overrides every other horizon status; a missing compatible
  observation receives `holdout_unavailable`. Evaluation never crosses a session boundary.
- **Bounded deterministic origins:** Each eligible epoch retains at most 256 possible origins using
  deterministic streaming decimation. The stride begins at one. When retained origins exceed 256,
  the evaluator removes every second retained origin and doubles the stride, also discarding the
  pending per-horizon state for each removed origin. The first possible origin is retained because
  its zero-based index is divisible by every stride. The selection uses no randomness and remains
  identical for the same manifest.
- **Per-epoch metrics:** An epoch and horizon contributes to aggregate metrics only after at least
  three evaluated origins. It records model MAE, persistence MAE, and signed model bias. Persistence
  predicts the `memory.current` value at the origin. Model and persistence use the same origins and
  holdouts. Relative MAE is calculated within an epoch as
  `sum(abs(model_bytes - actual_bytes)) / sum(max(origin_current_bytes, 1048576))`; the one MiB
  floor prevents empty or tiny containers from dominating the metric.
- **Aggregate metrics:** Every qualifying epoch has equal weight. Per horizon, the report presents
  mean epoch MAE, mean epoch persistence MAE, mean epoch signed bias, and mean epoch relative MAE.
  Forecast skill uses AvgRelMAE: `1 - exp(mean(log(max(model_mae / persistence_mae, 1e-6))))`. If persistence
  MAE is zero, the epoch remains in byte and relative-error aggregates but is excluded from skill.
  It is counted as `persistence_exact_model_exact` when model MAE is zero or
  `persistence_exact_model_error` otherwise. If model MAE is zero while persistence MAE is positive,
  the relative ratio is floored at `1e-6` before the logarithm. Skill is `N/A` when no epoch can
  contribute to it. An epoch with fewer than three evaluated origins is counted as
  `insufficient_origins` and is excluded from every aggregate metric.
- **Result shape and limits:** A non-eligible epoch produces one row with horizon `N/A` and its
  epoch-level status. An eligible epoch produces one row per fixed horizon. Rows sort by strict
  identity, epoch index, and numeric horizon duration. The evaluator limits simultaneously active
  epochs to 1024, total result epochs to 4096, and derives the maximum result rows as
  `max_result_epochs * horizon_count`, currently 16384. Retained origin state is bounded by 256
  origins per active epoch. Exceeding any limit fails the entire report atomically with an error
  naming the exceeded limit and advising the operator to split the manifest or reduce sessions.
- **Interpretation boundary:** MAE describes absolute error, relative MAE describes error relative
  to memory in use at the forecast origin, and skill describes performance relative to persistence.
  None establishes OOM risk, confirms a memory leak, or certifies that a workload is safe.
- **Alternatives considered:** Evaluate only the first eligible forecast; evaluate time-to-limit
  directly; configurable CLI horizons in v0.10; a separate evaluator regression; fixed origin
  strides; selecting origins after a third traversal; forcing a final origin; pooled point-level
  aggregates; a ratio of byte-level aggregate means; arithmetic mean of per-epoch skills; MAPE
  against actual holdout memory; headroom-to-memory-max normalization; a wide multi-horizon terminal
  row; 4096 report rows; and 4096 simultaneously active evaluation epochs.
- **Reason:** Fixed-horizon current-memory evaluation produces auditable targets without censored
  time-to-limit outcomes. Shared modeling ensures the evaluator measures the delivered forecast.
  Session-local holdouts prevent gaps from becoming false accuracy evidence. Deterministic
  decimation, epoch-equal aggregation, conservative numeric conversion, and named limits make the
  result reproducible and bounded enough for later Intelligence work.
- **Consequence:** v0.10 changes the public forecast-evaluation report contract and requires an
  updated report-format document, unit and integration tests for every status and limit, Debug and
  Release quality gates, and an approved CodeRabbit review. Duplicate JSON-key policy remains a
  separate required v0.10 decision before implementation; this ADR does not select that parser
  policy.

## ADR-049: Reject duplicate JSON object keys at every evidence boundary

- **Status:** Approved
- **Decision:** Evidence JSONL records and trend manifests reject every duplicate object key during
  parsing. This applies the I-JSON unique-name requirement to MemOptima's evidence and manifest
  boundaries. Key equality is evaluated after JSON escape decoding, so `"a"` and `"\u0061"` are
  duplicates. The parser does not apply Unicode normalization: distinct decoded Unicode sequences
  remain distinct JSON names, while schema-defined names remain ASCII.
- **Parser boundary:** Duplicate detection occurs before the JSON DOM is accepted. A shared internal
  parser callback maintains a stack of object-key sets and records the first duplicate, because a
  post-DOM check cannot recover a key silently overwritten by the JSON library. The callback tracks
  array element indexes to report an exact object path such as `$.containers[0].memory`. It does not
  require a custom SAX DOM builder or a replacement JSON library.
- **Nesting boundary:** Evidence records and manifests permit at most 64 simultaneously open JSON
  arrays or objects. The root object therefore has depth one, exactly 64 levels are valid, and
  opening a 65th level returns the new public `nesting_too_deep` code in both evidence and manifest
  error enums. A zero-allocation linear pre-scan counts brackets outside JSON strings before the DOM
  parser runs. It handles escaped quotes and backslashes but intentionally does not validate JSON
  syntax; the normal parser retains that responsibility. A callback-only depth check is rejected
  because it cannot stop the underlying parser from consuming a pathological input.
- **Error precedence:** For one input value, `nesting_too_deep` takes precedence over `invalid_json`,
  which takes precedence over `duplicate_key`. The pre-scan stops at the first excessive opening
  bracket, the DOM parse then decides syntactic validity, and duplicate detection is reported only
  after a syntactically valid DOM exists.
- **Diagnostics and public errors:** `EvidenceValidationErrorCode` and
  `TrendManifestParseErrorCode` each gain `duplicate_key`. For JSONL, the validation error includes
  the physical input line and the JSON path to the repeated member. For a manifest, the parse error
  includes the repeated member path; no synthetic physical line is reported. Evidence traversal
  renders its stable error code in brackets after that path. The parser retains raw diagnostic data
  and the existing terminal boundary escapes it when displayed.
- **Failure behavior:** The first duplicate key makes that JSONL record or manifest invalid. Schema
  validation does not continue against a DOM that no longer faithfully represents the input. Existing
  traversal behavior remains atomic: a malformed artifact or manifest produces no partial analysis
  report.
- **Resource boundary:** Key sets exist only while parsing one JSON value. Their memory cost is
  bounded by the maximum nesting and object width in the current bounded JSONL record or manifest,
  not by the number of records in an artifact. The new parser state requires focused fuzz coverage.
- **Compatibility:** Schema version 1 remains unchanged. MemOptima's writers construct JSON objects
  and cannot emit duplicate names, so artifacts produced by MemOptima remain valid. Rejection of
  ambiguous third-party input is an intentional trust-boundary tightening.
- **Verification:** Tests cover top-level and nested duplicate keys, escaped-equivalent keys,
  duplicate unknown keys, and duplicate manifest `artifacts` keys. They also prove that distinct,
  non-normalized Unicode sequences remain separate keys. Depth tests cover exactly 64 and 65 levels,
  arrays and objects, brackets in strings, and escaped quotes. A parser fuzz target exercises both
  depth and duplicate tracking with untrusted input.
- **Alternatives considered:** Reject duplicates only for schema-defined fields; retain
  last-value-wins behavior; replace the JSON library with a stricter parser; or perform a duplicate
  check after DOM construction; map excessive nesting to `invalid_json`; omit a depth limit; enforce
  the limit through the parser callback; or build a DOM through a custom SAX handler.
- **Reason:** Different tools can interpret duplicate names differently. Last-value-wins parsing can
  make an auditor and MemOptima analyze different manifest or evidence content. Detecting every
  duplicate during parsing has the same boundary cost as schema-specific detection and preserves an
  auditable source of truth.
- **Consequence:** This is a public validation-error expansion within schema version 1. Evidence and
  manifest parsing share the internal duplicate detector, presentation continues to use the v0.9.1
  terminal-safety boundary, and implementation must preserve all existing resource and lifecycle
  protections.

## ADR-050: Keep strict JSON fuzzing opt-in and corpus-backed

- **Status:** Approved
- **Decision:** MemOptima provides an opt-in Clang `fuzz` preset and
  `MEMOPTIMA_BUILD_FUZZERS=ON` option for libFuzzer targets. The initial target exercises the
  private strict JSON parser for 60 seconds with a 65536-byte maximum input, a 512 MiB allocation
  limit, and a JSON dictionary. It checks semantic parser invariants with traps in addition to
  AddressSanitizer and UndefinedBehaviorSanitizer findings.
- **Corpus:** A normal compiler-independent corpus runner executes every strict-JSON seed during
  CTest. Every minimized libFuzzer finding is added to that corpus as a permanent regression case.
- **Scope:** The initial changes cover `parse_strict_json`, `parse_evidence_record`, and
  `escape_terminal_text`. Fuzzing never runs as an unbounded regular CI or pull-request check.
- **Reason:** The parser is stateful and processes untrusted input. Unit tests cover chosen cases,
  while fuzzing explores unexpected byte sequences and the corpus prevents regressions after a fix.

## ADR-051: Share a memory-current forecast primitive across analysis features

- **Status:** Approved
- **Decision:** MemOptima exposes the lower-level public `forecast/memory_current_forecast`
  interface. `MemoryCurrentObservation` contains only a timestamp and `memory.current` bytes.
  `fit_memory_current_forecast` fits the timestamped observations and returns a
  `MemoryCurrentForecast` with an availability status and, when valid, its growth rate. The fitted
  forecast projects a caller-supplied elapsed duration through `project_after`.
- **Projection contract:** A projection uses only the observations supplied to fitting. It clamps a
  negative result to zero, rounds the result to the nearest whole byte, and reports
  `numeric_result_unavailable` if fitting or conversion cannot produce a finite representable
  unsigned 64-bit result. `project_after` measures forward from the latest fitted observation; a
  negative duration is not a valid operational projection. Projection does not incorporate a
  memory limit. `estimate_duration_to` derives a floor-rounded duration from a caller-supplied
  current byte value to a strictly greater target byte value using the model's private
  high-precision regression state. It reports unavailable, non-positive-growth, invalid-target,
  or out-of-range results without naming a memory limit.
- **Layering:** `memory_limit_forecast` retains memory-max-specific policy such as unlimited,
  unstable, and already-reached limits, but derives its growth rate and time-to-limit calculation
  from the shared primitive. It preserves streaming operation through a shared constant-space
  `MemoryCurrentForecastAccumulator`. Trends use the shared fit for their rate and limit context.
  Forecast evaluation fits at each origin and projects at the selected holdout elapsed duration. No
  consumer keeps a competing regression implementation.
- **Validation:** The primitive requires at least three observations spanning ten seconds with
  strictly increasing timestamps. Its distinct availability statuses preserve the existing
  insufficient-observation, insufficient-window, non-increasing-timestamp, and numeric-result
  diagnostics. `MemoryLimitForecastAvailability` and `EvidenceForecastStatus` each expose a
  stable `numeric_result_unavailable` variant so that the CLI does not misrepresent this distinct
  condition as non-positive growth or an out-of-range time-to-limit estimate.
- **Alternatives considered:** A generic public linear-regression library was rejected because
  MemOptima currently has one concrete domain and a generic numerical API would widen the public
  contract without a second validated use. Keeping separate private regressions was rejected
  because forecast evaluation would no longer measure the model used by operational commands.
- **Reason:** One narrowly typed model makes the forecast methodology auditable, removes drift
  between evaluation and delivery, and keeps memory-limit policy above the reusable
  memory-current boundary.

## ADR-052: Preserve forecast-evaluation exclusion and diagnostic status separately

- **Status:** Approved
- **Decision:** Each public `ForecastEvaluationRow` keeps `status` as its primary final
  disposition and adds an optional stable `underlying_status`. An incomplete source session sets
  the primary status to `excluded_incomplete_session` for every row in that session. The optional
  underlying status records the result that the row would have had if the session had completed,
  including `evaluated`, `horizon_below_sampling_interval`,
  `historical_current_memory_unavailable`, or a continuity diagnostic. Summary status counts use
  the primary status only.
- **Unavailable-memory continuity:** Consecutive observations for one strict container identity
  with unavailable `memory.current` form one unavailable epoch and produce one
  `historical_current_memory_unavailable` row. The epoch ends only when the identity regains an
  available value, is absent from a later sample, or the session ends. An unavailable epoch that
  is followed by absence remains an unavailable diagnostic; it does not emit a second redundant
  continuity row. A later available value starts a new forecast epoch.
- **Presentation:** The human-readable report adds an `UNDERLYING STATUS` column. It displays
  `N/A` when no primary exclusion masks an underlying result. The report remains read-only and
  does not interpret unavailable memory data as an OOM, leak, or anomaly signal.
- **Alternatives considered:** Combining all exclusion and diagnostic states into one enum was
  rejected because it creates an unstable cross-product of statuses. A free-form diagnostic string
  was rejected because it is not a stable public contract. Retaining one row per unavailable
  observation was rejected because it inflates reports without adding evidence.
- **Reason:** A final exclusion should not erase the data-quality reason that made a row
  operationally interesting. Coalesced unavailable episodes make reports bounded and auditable.

## ADR-053: Release forecast-evaluation integrity as version 0.10.0

- **Status:** Approved
- **Decision:** MemOptima's next public release is version `0.10.0`. CMake remains the single
  source of truth for the generated application version, `memoptima --version`, and the
  application version written into new evidence artifacts. The evidence and trend-manifest schema
  versions remain `1`.
- **Reason:** v0.10 introduces a shared public memory-current forecast primitive, a changed public
  forecast-evaluation report model with stable underlying diagnostics, strict JSON trust-boundary
  validation, and a changed forecast-evaluation table. A minor version communicates these
  backward-compatible but material public-contract additions.
- **Consequence:** Release preparation updates the CMake version, installs the v0.10 scope
  document, verifies the exact application version in Debug and Release installations, records the
  completed quality gates in a v0.10 verification document, and requires owner approval before a
  Git tag or GitHub release is created.

## ADR-054: Preserve valid forecast-evaluation evidence across epoch closure

- **Status:** Approved
- **Decision:** A forecast-evaluation epoch that has acquired valid in-epoch origin and holdout
  pairs retains those pairs when it closes because a container is absent from a later sample,
  `memory.current` becomes unavailable, or a timestamp ceases to increase. The evaluator emits
  normal per-horizon result rows for an epoch that otherwise satisfies forecast eligibility; it
  does not replace those rows with one `N/A` continuity row solely because the epoch later closes.
- **Closure provenance:** `ForecastEvaluationRow` gains an optional stable
  `closure_reason`, independent of `status` and `underlying_status`. It is absent for the normal
  end of a session and records one of `container_not_observed_continuously`,
  `historical_current_memory_unavailable`, or `non_increasing_timestamps` for an early closure.
  `status` remains the outcome for one horizon. `underlying_status` remains exclusively the result
  masked by `excluded_incomplete_session`.
- **Nominal cadence diagnostic:** If no actual compatible holdout is observed for a horizon and no
  positive integer multiple of the declared sampling interval falls within the configured holdout
  tolerance, the row status is `horizon_not_aligned_with_nominal_interval`. This describes nominal
  cadence, not an impossibility claim: an actual timestamp in the tolerance window remains a valid
  holdout and takes precedence. A horizon shorter than the declared interval remains
  `horizon_below_sampling_interval`.
- **Time-to-limit range:** `forecast evidence` converts a shared duration estimate to signed
  operational milliseconds only after checking representability. A duration above the signed
  `std::chrono::milliseconds` range reports the existing stable
  `time_to_limit_out_of_range` status. Available durations use the shared operational-duration
  formatter; they are never multiplied into a narrower duration unit for presentation.
- **Compatibility:** Evidence and trend-manifest schema versions remain `1`. This decision adds
  public forecast-evaluation data and status values, corrects an erroneous forecast-evidence
  estimate, and does not alter the forecast model, horizon durations, aggregation formulas, or
  read-only behavior.
- **Verification:** Tests must prove that valid pairs before each early closure remain in both
  rows and aggregates; closure provenance remains visible; nominally unaligned 45-second and
  four-minute intervals are distinguished from genuinely missing holdouts; an actual jittered
  timestamp still wins over nominal alignment; and unrepresentable time-to-limit durations never
  reach presentation arithmetic.
- **Alternatives considered:** Discard an entire epoch after any continuity break; overload
  `underlying_status` with closure provenance; infer absolute holdout impossibility from a declared
  interval; or keep the unchecked duration conversion. These alternatives respectively discard
  valid evidence, blur two independent meanings, ignore actual timestamps, or permit incorrect
  user-facing estimates.
- **Reason:** A later discontinuity cannot invalidate an origin and holdout pair that was already
  valid within the same epoch. Forecast evaluation must preserve such evidence without presenting
  nominal cadence as a claim about actual observed time. Time-to-limit output must fail closed when
  its duration cannot be represented safely.

## ADR-055: Release forecast-evaluation corrections as version 0.10.1

- **Status:** Approved
- **Decision:** MemOptima's next public release is version `0.10.1`. CMake remains the single
  source of truth for the generated application version, `memoptima --version`, and the
  application version written into new evidence artifacts. Evidence and trend-manifest schema
  versions remain `1`.
- **Reason:** The release corrects loss of valid forecast-evaluation evidence after early epoch
  closure, distinguishes nominal horizon-cadence gaps from missing holdouts, bounds time-to-limit
  presentation before signed-duration conversion, and hardens fuzz toolchain capability reporting.
  These are backward-compatible correctness, safety, and developer-experience corrections rather
  than a new feature set.
- **Consequence:** Release preparation updates the CMake version, installs the v0.10.1 scope
  document, verifies the exact application version in Debug and Release installations, records the
  completed quality gates in a v0.10.1 verification document, and requires owner approval before a
  Git tag or GitHub release is created.

## ADR-056: Define schema-v1 assessment signal semantics before Intelligence work

- **Status:** Approved
- **Decision:** Version 0.11 retains evidence schema version `1` and separates current
  observations, cumulative history, interval observations, context, and insufficient evidence.
  Raw schema-v1 measurements are the only input to new assessment conclusions. Existing embedded
  `assessment` objects are legacy point-in-time results and never evidence for new conclusions.
- **Hierarchical event attribution:** Schema v1 records only `memory.events`, whose counters are
  hierarchical. A version 0.11 event statement therefore names the observed cgroup or its
  descendants; it does not claim that the event occurred in the Docker container's own leaf cgroup.
  Local attribution through `memory.events.local` is deferred to a future schema version.
- **Compatible collection pair:** An identity is the lower-case full Docker ID together with its
  cgroup path. A pair requires that identity in two immediately consecutive `sample_sequence`
  records in one session, strictly increasing capture times, and the metric required for the
  particular conclusion. Session boundaries, an absent identity, identity changes, unavailable
  metrics, and non-increasing time end continuity; pairs never span an absent sample. Each event
  counter tracks its own compatible-pair count. The report also tracks complete intervals, where
  all four event counters are available, as a separate stricter aggregate.
- **Identity validation and presentation:** Within one sample, a repeated full identity is an
  artifact error, but the same Docker ID with different cgroup paths is accepted as distinct
  identities. This deliberately relaxes the former inspector-only repeated-ID rejection to match
  trend analysis. Public inspection results retain both the normalized lower-case `container_id`
  and untrusted `cgroup_path`, sort by that pair, and require terminal escaping at presentation.
  The `inspect evidence` container table always has a `CGROUP PATH` column because an ID prefix
  cannot distinguish same-ID identities. `forecast evidence` still groups by ID alone; aligning it
  with this identity contract is recorded as required follow-up work before it consumes such
  artifacts for a multi-identity conclusion.
- **Counter delta contract:** For a compatible pair, a positive counter delta states **at least**
  that many events across the two collection passes; a reset followed by events cannot make that
  lower bound false. A
  zero delta states only that the difference provides no new event evidence. A negative delta is a
  reset or continuity break for that counter and returns insufficient evidence for that counter;
  it does not invalidate a positive lower-bound contribution from another available counter in the
  same pair. A reset observation counts a pair with at least one decreasing available event
  counter, independently of whether all four counters are available. The first compatible sample
  has no interval conclusion. Schema-v1 capture timestamps occur after collection passes rather
  than at individual event or PSI reads. Version 0.11 therefore retains PSI
  `total_microseconds` only as cumulative context and does not derive an interval stall share.
  PSI averages remain context.
- **Causality boundary:** `memory.events.high` is direct-reclaim/throttling evidence, `max` is an
  attempted hard-limit crossing, `oom` is an allocation path about to fail, and `oom_kill` is a
  kill by an OOM killer. None alone proves a present incident or a local `memory.max` cause. An
  `oom_kill` increase without an `oom` increase may be presented only as possible host-wide-pressure
  context, never as cause.
- **Schema-v1 cache boundary:** `memory.stat.file`, `anon`, `memory.swap.current`, limits, and PSI
  averages are contextual measurements. Schema v1 lacks the cache-list, dirty/writeback, and
  workingset-refault evidence required for reclaimable-cache or cache-thrashing claims; those
  claims are prohibited until a separately approved schema version provides the data.
- **Legacy serialization:** Because schema v1 requires an `assessment` object, serialization uses
  a dedicated frozen legacy assessment derivation exclusively for that object. The object preserves
  one stable meaning across every v1 artifact and is never used by version 0.11 analysis. Live
  assessment derives new semantics separately. `inspect evidence` validates but does not display or
  aggregate the embedded object.
- **Public CLI contract:** Live `assess` must not render a nonzero lifetime event counter as
  `Critical now`; it separates current boundary observations from cumulative event history.
  `inspect evidence` removes present-tense `highest_risk` output and instead reports neutral raw
  evidence-session observations. `containers` continues to display raw observations and labels
  event counters as cumulative hierarchical values where relevant. The approved exact contracts
  appear below.
- **Shared presentation text:** The CLI presentation layer owns one tested constant for cumulative
  hierarchical event-counter meaning: `Cumulative since the container's cgroup was last created
  (typically the last container start). Event time is unknown. Counts include descendant cgroups.`
  All raw and assessment formatters reuse it. PSI labels likewise distinguish kernel-smoothed
  averages from cumulative stall totals.
- **Neutral live-observation API:** `ContainerObservationSummary` is the public core model for
  live `assess` presentation. It retains the typed raw `CgroupMemorySnapshot`, identity, a
  neutral `above_high` boundary state, and a `complete`, `partial`, or `insufficient` evidence
  status. The status considers only current memory, high and maximum boundaries, and the four
  `memory.events` counters. PSI, swap, anonymous memory, and file-backed memory are contextual:
  unavailable contextual metrics are reported separately and never downgrade the status. The type
  contains no risk, severity, finding, recommendation, or historical-interval fields. It replaces
  the live uses of `DockerContainerAssessment`; that obsolete public API has been removed. The
  frozen `CgroupMemoryAssessment` remains solely for schema-v1 embedded assessment serialization
  and its direct legacy unit tests.
- **Raw command contract:** `containers` retains its full container IDs and raw columns but changes
  headers to `OOM KILLS*` and `PSI SOME AVG10**`, then prints ASCII explanatory footnotes whenever
  it prints data rows. `container <FULL_ID>` retains raw detail and labels its events cumulative,
  its PSI averages smoothed, and its PSI total cumulative stall time; it adds no interpretation.
  It preserves the existing `Events` and `Memory pressure` section names and renders each note
  immediately after its section heading, before any values. Raw event rows remain in kernel-file
  order (high, max, oom, oom_kill); the later `assess container` report intentionally orders them
  by operational relevance instead.
- **Assessment summary contract:** `assess containers` has the fixed columns `CONTAINER`,
  `CURRENT`, `MEMORY.MAX`, `OF MAX`, `ABOVE HIGH`, `OOM KILLS*`, `OOM EVENTS*`, and
  `EVIDENCE`. IDs begin with a collision-free 12-character prefix and rows sort by full ID.
  `ABOVE HIGH` is yes only for an available current value at or above a finite high boundary, no
  only for an available current value below a finite high boundary, and N/A otherwise. Evidence is
  insufficient when current and both displayed OOM counters are unavailable; otherwise it is
  complete when every table metric is available and partial when one or more are unavailable. The table has no
  risk, critical, healthy, color, ranking, finding, or recommendation semantics.
- **Assessment scan time contract:** The CLI records system-clock timestamps immediately before
  and immediately after each live Docker scan. Assessment formatters receive that scan window,
  not a per-container timestamp: a one-second window renders `Observed at`, while a window crossing
  displayed UTC seconds renders `Observed between`. Both forms say they describe a scan of all
  supported containers. This intentionally avoids implying an atomic per-container observation,
  preserves the scanner's deterministic filesystem-only API, and does not change evidence schema
  version 1.
- **Assessment detail contract:** `assess container <FULL_ID>` has full escaped identity, escaped
  cgroup path, and the scan-time header defined above, then fixed `Current boundary observations`,
  `Cumulative event history`, `Context`, and `Evidence availability` sections. Event order is
  oom_kill, oom, max, high. It explains `oom_kill` as an OOM-killer action with either cgroup-limit
  or host-wide-pressure context, `oom` as a failed reclaim/allocation path, `max` as a reclaim
  trigger that can be normal at the limit, and `high` as throttling/direct reclaim. These are fixed
  approved strings, not free-form conclusions. The Context section identifies file-backed memory
  as including filesystem cache, tmpfs, and shared memory without making a reclaimability claim.
  The output finishes with its fixed non-prediction,
  non-diagnosis, and non-recommendation boundary statement.
- **Inspection contract:** `inspect evidence` does not summarize embedded assessments. Its neutral
  container table reports presence and unavailable samples. Its event-observation table reports
  per-counter lower-bound sums, compatible intervals, and resets. Both tables begin with the same
  abbreviated `CONTAINER` and full escaped `CGROUP PATH` columns and preserve the same
  `(container_id, cgroup_path)` ordering and identifier-prefix widths. `INTERVALS` is exclusively
  the complete-event interval count: intervals where all four counters were available. An
  individual counter may have evidence from more intervals when another counter was unavailable.
  `UNAVAILABLE SAMPLES` is deliberately limited to absent `memory.current` or one of those four
  event counters; unavailable limits, memory.stat, swap, and PSI are contextual schema-v1 data and
  do not change this table's availability count. A zero reports no observed counter increments in
  compatible intervals, not absence of events. It
  explains that legacy embedded assessments remain in the artifact but are not used or summarized.
  PSI interval presentation is deferred.
- **Public API and verification:** `EvidenceInspectionSummary` removes the legacy risk and
  coverage aggregation fields and adds neutral presence, unavailable-sample, per-counter
  interval-count, event-delta, complete-interval, and reset fields. Inspection retains only the
  previous observation and accumulators per identity, not every observation, and rejects an
  artifact with more than 4,096 identities. It detects every unsigned aggregation overflow and
  returns an error instead of wrapping. Golden tests cover every fixed statement,
  zero/nonzero/unavailable counters, per-counter availability, reset and continuity cases, unique
  abbreviations, absent metrics, ASCII footnotes, escaped text, identity-limit and overflow errors,
  and absence of forbidden assessment words. Release notes
  identify the changed human-readable headers and output contracts. A future public
  `evidence::ContainerIdentity` type is deferred until another evidence-stream consumer needs
  typed event counters; the inspector does not depend on the higher-level trends identity type.
  One `EvidenceInspectionEventCounterSummary` stores an unsigned lower-bound sum and a compatible
  interval count. A zero interval count alone represents N/A; a nonzero count with a zero sum
  represents no observed increase. The type therefore does not use an optional lower-bound value.
  Its four named fields are `oom_kills` (`memory.events.oom_kill`), `oom_events`
  (`memory.events.oom`), `max_events` (`memory.events.max`), and `high_events`
  (`memory.events.high`), in operational-priority order. The summary also retains complete-event
  interval and reset-observation counts. Equality is value-based to support whole-result tests.

- **Alternatives considered:** Require `memory.events.local` in v0.11; infer leaf-cgroup status
  from Docker discovery; treat zero delta as proof of no event; calculate a signed negative delta
  after reset; silently map insufficient evidence to low risk; write newly interpreted values into
  the existing schema-v1 assessment object; add cache/refault fields without a schema version; use
  an optional lower bound beside the interval count; duplicate four counter field pairs; or use an
  enum-indexed counter array. These alternatives respectively make all v1 event conclusions
  unavailable, overstate attribution, overstate absence, invent invalid counter arithmetic, hide
  missing evidence, give one field two meanings, break the closed evidence contract, represent one
  availability fact twice, duplicate counter semantics, or make `oom` and `oom_kill` easier to
  exchange accidentally.
- **Reason:** Intelligence features require evidence whose scope, time interval, attribution, and
  limits are explicit. Preserving a frozen legacy object maintains artifact compatibility while
  allowing future analysis to make conservative interval conclusions from raw retained data.
- **Consequences:** The implementation requires a separate legacy serialization path, a new live
  assessment model, changed `assess` and `inspect evidence` output contracts, documented stable
  statuses, unit and integration coverage for every continuity and delta case, and owner approval
  of the public presentation before coding. It does not implement schema v2, anomaly detection,
  leak diagnosis, recommendations, or automatic action.

## ADR-057: Bound untrusted schema-v1 values before analysis and presentation

- **Status:** Accepted
- **Decision:** Evidence schema version `1` continues to use the existing validation error code
  `invalid_value`, but evidence readers reject every free-text value longer than 4,096 bytes.
  The bounded fields are container and discovery-warning `cgroup_path`, discovery-warning
  `detail`, unavailable-metric and unavailable-evidence `source` and `detail`, legacy finding
  `recommendation`, and terminal failure `detail`. The existing 64-byte printable-ASCII rule for
  `application_version` remains stricter and unchanged. `session_end.completed_sample_count` must
  also fit an unsigned 32-bit JSON number before shared traversal converts it to `uint32_t`. These
  bounds are applied in `parse_evidence_record`, before evidence inspection, trend analysis, or
  forecast evaluation retains, converts, or formats the values.
- **Reason:** These three consumers render a full escaped cgroup path in dynamically sized
  tables. Without a trust-boundary limit, one artifact-controlled path can expand every padded
  table row; terminal escaping can expand malformed UTF-8 bytes fourfold. The writer produces a
  cgroup mount path plus at most two directory names of at most 255 bytes each, far below 4,096
  bytes. The sampler likewise writes `completed_sample_count` from a `uint32_t`; validating that
  range prevents an artifact-controlled narrowing conversion. The limits therefore preserve all
  writer-produced schema-v1 artifacts while bounding deliberately malformed input.
- **Consequences:** Artifacts containing an affected field longer than 4,096 bytes are rejected
  without a schema-version change. With 4,096 identities and maximally escaped paths, the bounded
  worst-case rendered path contribution remains substantial: about 128 MiB across the two
  `inspect evidence` tables, 64 MiB for `trends analyze`, and 256 MiB for `forecast evaluate`.
  This is an intentional finite bound, not a claim of constant-memory rendering. A future shared
  table renderer may stream rows directly to standard output, but that is outside version 0.11.
- **Alternatives considered:** Truncate paths only in formatters (rejected because it breaks the
  full-identity output contract and can hide identity distinctions); leave all values unbounded
  (rejected because a known local-artifact denial-of-service path remains); or call the bound
  `PATH_MAX` (rejected because Linux `PATH_MAX` includes a terminating NUL and is not a universal
  kernel path-depth limit).

## ADR-058: Use independent review and CodeQL as durable pull-request gates

- **Status:** Accepted
- **Decision:** Every pull request requires owner approval, an independent review, green quality
  checks, and an applicable CodeQL code-scanning result before merge. CodeQL analyzes C and C++
  through an explicit Release CMake build on pull requests and pushes to `main`. Automated review
  services such as CodeRabbit remain useful supplementary evidence and should be requested when
  available, but service quotas or temporary unavailability do not block a pull request that has
  completed the required independent review and automated quality/security checks. The pull
  request records any unavailable automated review service.
- **Reason:** A mandatory dependency on a quota-limited external review service can stop security
  fixes and release preparation without improving the underlying evidence. Independent review
  preserves human judgment, existing quality checks preserve build and runtime validation, and
  CodeQL adds repeatable C/C++ security analysis that is not tied to an AI-review quota.
- **Consequences:** Pull requests continue to receive CodeRabbit review whenever its service is
  available. When it is unavailable, the author documents this in the pull request and follows
  the remaining required gates. CodeQL alerts require review before merge but do not replace the
  project's C++23 correctness, architecture, or test review.
- **Alternatives considered:** Keep CodeRabbit as the only mandatory automated review gate
  (rejected because its free-service quota blocks otherwise verified changes); replace it with a
  different quota-limited AI reviewer (rejected because it recreates the same operational risk);
  or remove independent review entirely (rejected because static analysis cannot assess project
  semantics and architecture).

## ADR-059: Build the quality baseline with independent compilers and reproducible action updates

- **Status:** Accepted
- **Decision:** Quality CI keeps the existing GCC Debug sanitizer and Release/Valgrind jobs and
  adds a separate Clang 22 Debug sanitizer job. Debug presets enable libstdc++ runtime assertions
  through `_GLIBCXX_ASSERTIONS`; Release builds do not enable them. The reusable `clang-debug`
  CMake configure, build, and test presets make the CI configuration available locally. GitHub
  Actions are pinned to reviewed commit SHAs, and Dependabot opens weekly pull requests for
  GitHub Actions updates so pinning does not prevent routine security maintenance.
- **Reason:** GCC and Clang diagnose different C++ problems and can expose standard-library
  compatibility issues before a release or fuzzing run. libstdc++ assertions detect invalid
  standard-library preconditions that address sanitizers may not detect. Commit-SHA action pins
  prevent an action tag from changing the CI supply chain unexpectedly, while Dependabot keeps
  those reviewed pins current.
- **Consequences:** A pull request must pass both GCC and Clang Debug sanitizer checks in addition
  to the existing Release, format, and CodeQL checks. Developers can reproduce the Clang check
  with `cmake --preset clang-debug`, `cmake --build --preset clang-debug`, and
  `ctest --preset clang-debug`. Dependabot update pull requests receive the same required review
  and quality gates as source changes.
- **Alternatives considered:** Build only with GCC (rejected because compiler diversity catches
  different failures); enable `_GLIBCXX_ASSERTIONS` in release binaries (rejected because it is a
  development and CI diagnostic rather than a distribution policy); keep moving action tags
  (rejected because a tag can change without review); or pin actions without an update mechanism
  (rejected because known action updates could remain unreviewed indefinitely).

## ADR-060: Establish an actionable clang-tidy baseline before enforcing it

- **Status:** Accepted
- **Decision:** MemOptima provides an opt-in `memoptima_clang_tidy_check` CMake target and a
  matching `clang-tidy` preset. Its initial profile enables only `clang-analyzer-*`,
  `bugprone-*`, `cert-*`, `performance-*`, and `concurrency-*`. The corresponding Clang 22 CI
  job is informational while the initial baseline is measured and each actionable finding is
  resolved or deliberately scoped out in a later approved decision. It does not use
  `readability-*`, `modernize-*`, or the full `cppcoreguidelines-*` profile.
- **Reason:** The selected checks focus on correctness, unsafe behavior, performance, and
  concurrency rather than broad stylistic rewrites. A separate target avoids silently adding
  static analysis to every local compilation and makes the exact CI invocation reproducible.
  Establishing the baseline before making the job merge-blocking prevents historical findings
  from being ignored behind a permanently failing check.
- **Consequences:** Developers can run `cmake --preset clang-tidy` followed by
  `cmake --build --preset clang-tidy --target memoptima_clang_tidy_check`. The next quality step
  is to classify and address the baseline output; only then may an approved decision turn the CI
  job into a required gate. Each newly reported warning must receive a concrete fix, justified
  suppression, or a documented configuration decision.
- **Alternatives considered:** Enable all clang-tidy checks immediately (rejected because large
  style-focused output obscures production findings); run clang-tidy as part of every compiler
  invocation (rejected because it increases ordinary build cost and makes the tool less
  discoverable); or make the first baseline a required green check (rejected because existing
  findings need explicit classification before they can be meaningfully enforced).

## ADR-061: Prevent new clang-tidy findings while the historical baseline is reduced

- **Status:** Accepted
- **Decision:** The required `Clang-Tidy required full checks` job analyzes every production and
  regular test translation unit with the complete root `.clang-tidy` profile and treats every
  finding as an error. Production code uses only the root `.clang-tidy`; no subdirectory override
  is permitted beneath `src/`. `tests/.clang-tidy` inherits the project profile and disables only
  `bugprone-unchecked-optional-access` because GoogleTest assertion macros terminate the test path
  in a way the analyzer does not model. libFuzzer entry points matching `tests/fuzz/*_fuzz.cpp` are
  excluded because they are built only by the fuzz preset and are absent from the Clang-Tidy
  compilation database; their corpus runners and invariants remain checked. The informational
  baseline and `Clang-Tidy changed lines` jobs are removed because the required full job covers all
  analyzed production and regular test code.
  The project profile enables `clang-analyzer-*`, `bugprone-*`, `cert-*`, `performance-*`, and
  `concurrency-*`; it disables `performance-enum-size`. Its header filter
  covers both the public `include/memoptima/` tree and every private header under `src/`, which are
  analyzed in their production inclusion context.
- **Reason:** Empty production and test baselines permit the entire selected profile to become one
  merge-blocking check without maintaining an informational duplicate or a second, partial list of
  checks. A separate changed-line check would find no diagnostic that the full check does not.
  `performance-enum-size` has no material production benefit for MemOptima's
  non-array enum uses, while changing numerous public enum underlying types would add broad API
  churn. The test-only optional suppression preserves other bug-prone checks in tests.
- **Consequences:** A pull request that adds any enabled diagnostic to production or regular test
  code fails the required job, including diagnostics outside the diff. Private-header diagnostics
  receive the same coverage as public-header diagnostics. The required status-check ruleset must
  remove `Clang-Tidy changed lines` when its workflow job is removed.
  Every Clang-Tidy version upgrade is made in a dedicated pull request that resolves its newly
  reported findings before the upgrade is merged; it is never combined with a functional change.
  Manual review also found a dynamically initialized `std::filesystem::path` array in
  the Docker cgroup scanner that LLVM 22 did not report; it was refactored before
  `cert-err58-cpp` entered the required profile. A source suppression requires a nearby comment naming
  the invariant or intentional
  structure the analyzer cannot prove, and its addition must be called out in the pull request
  description for review.
- **Alternatives considered:** Delay all enforcement until the baseline is empty (rejected because
  new findings could accumulate); retain a required changed-line job (rejected because the full
  check detects every diagnostic it could find); disable all test analysis (rejected because other
  checks remain valuable); or change every enum underlying type (rejected because the negligible
  memory saving does not justify broad public API churn).

## ADR-062: Preserve schema-validation diagnostics during evidence traversal

- **Status:** Approved
- **Decision:** Evidence traversal operates normally until it encounters its first
  schema-validation diagnostic. Before that point, a lifecycle, input-reader, or sink failure is
  returned immediately and later records are not validated. After the first schema-validation
  diagnostic, traversal enters validation-only mode: it continues reading and schema-validating
  records but does not evaluate lifecycle rules or deliver further records to the sink. It collects
  at most 20 schema-validation diagnostics. At end of input, those diagnostics are returned
  instead of the end-of-input lifecycle check for a missing `session_start` record. If input
  reading fails while in validation-only mode before the diagnostic limit is reached, traversal
  returns the collected validation diagnostics followed by `Reading stopped: <input-reader detail>`.
  The reading diagnostic is separate from the limit of 20 schema-validation diagnostics.
  Records delivered before validation-only mode remain provisional under the existing artifact-sink
  contract.
- **Reason:** Continuing lifecycle checks after skipping a malformed record can manufacture a
  secondary error, such as a discontinuous sample sequence. That error can hide earlier and later
  schema diagnostics, and continuing sink delivery can make a consumer report an error derived
  from an incomplete stream. Validation-only mode reports the primary malformed-input evidence
  without manufacturing those secondary conditions.
- **Consequence:** Valid artifacts and the public traversal API retain their behavior. Invalid
  artifacts can report multiple schema diagnostics rather than a secondary lifecycle or sink
  failure. A read failure after validation diagnostics is reported as a final, separately bounded
  condition without a synthesized physical line number, because the input reader does not expose
  one. Tests cover normal lifecycle failures, validation-only traversal, reader failure after a
  validation failure, sink suppression, and the 20-diagnostic limit.
- **Alternatives considered:** A common pre-return precedence helper (rejected because it stops at
  the first secondary failure and hides later schema diagnostics); continuing lifecycle checks while
  filtering secondary errors (rejected because it is fragile and still delivers records to sinks
  after malformed input); and including a physical line number for input-reader failures (deferred
  because the reader does not expose that information).

## ADR-063: Extend terminal escaping with a pinned Unicode policy

- **Status:** Approved
- **Decision:** This decision extends ADR-047 without changing its existing byte-oriented rules.
  Literal backslashes, newline, carriage return, and tab continue to use `\\`, `\n`, `\r`, and
  `\t`; other C0 controls, DEL, and invalid UTF-8 bytes continue to use uppercase `\xHH` escapes;
  C1 controls continue to use decoded Unicode escapes. In addition, MemOptima escapes a valid
  Unicode scalar when it belongs to the following policy pinned to Unicode version 16.0.0:

  | Source | Escaped code points |
  | --- | --- |
  | `Cf` | U+00AD; U+0600-U+0605; U+061C; U+06DD; U+070F; U+0890-U+0891; U+08E2; U+180E; U+200B-U+200F; U+202A-U+202E; U+2060-U+2064; U+2066-U+206F; U+FEFF; U+FFF9-U+FFFB; U+110BD; U+110CD; U+13430-U+1343F; U+1BCA0-U+1BCA3; U+1D173-U+1D17A; U+E0001; and U+E0020-U+E007F. U+2065 is deliberately excluded because it is not assigned `Cf` in Unicode 16.0.0. |
  | `Zs`, `Zl`, `Zp` | Every `Zs` scalar except U+0020, plus U+2028 and U+2029. The Unicode 16.0.0 `Zs` values are U+00A0, U+1680, U+2000-U+200A, U+202F, U+205F, and U+3000. |
  | `Co` | U+E000-U+F8FF, U+F0000-U+FFFFD, and U+100000-U+10FFFD. |
  | Explicit invisible scalars outside those categories | U+034F; U+17B4-U+17B5; U+180B-U+180D; U+180F; U+FE00-U+FE0F; U+E0100-U+E01EF; U+115F; U+1160; U+3164; and U+FFA0. |
  | Noncharacters | U+FDD0-U+FDEF, and U+`p*10000 + FFFE` and U+`p*10000 + FFFF` for every plane `p` from 0 through 16. |

  Every decoded Unicode scalar in this policy uses `\u{X}` with the minimal number of uppercase
  hexadecimal digits. `Cn` scalars, and `Mn` scalars other than the explicit list, remain unchanged:
  escaping every unassigned scalar would require a broader version-specific policy, while ordinary
  combining marks are legitimate text despite the remaining risk of visually disruptive combining
  sequences.
- **Verification:** The implementation keeps an independently maintained, sorted range table and
  uses binary search. Tests vendor Unicode 16.0.0 `UnicodeData.txt` at
  `tests/data/unicode/16.0.0/UnicodeData.txt`, its Unicode License v3 notice at
  `tests/data/unicode/LICENSE`, and an attribution in the repository's third-party notices. A
  build-time generator validates the file's pinned SHA-256 and derives a generated test-only header
  from `Cf`, `Zs` except U+0020, `Zl`, `Zp`, and `Co`, including `<..., First>` and `<..., Last>`
  range pairs. The generated policy adds the explicit scalars and noncharacter formula without
  reading files at fuzz runtime. A deterministic test compares the implementation and generated
  policy for every scalar U+0000 through U+10FFFF. The terminal-text corpus runner and libFuzzer
  invariant use the generated policy and verify valid UTF-8 output with no escaped-policy scalar
  emitted raw. A Unicode-version upgrade is a dedicated pull request that changes the vendored UCD,
  its hash, the implementation table, and the generated-policy tests together.
- **Reason:** The ADR-047 list omits invisible format characters such as U+2061-U+2064 and tag
  characters. These can hide or alter artifact-derived terminal text without using a byte control.
  A pinned Unicode data source makes the boundary auditable and prevents the fuzzer from sharing the
  implementation's manually maintained table.
- **Consequence:** Terminal output changes intentionally for text containing a covered scalar. For
  example, a path containing U+00A0 displays `\u{A0}` rather than a visually ambiguous space.
  Escapes are ASCII, so table byte-width calculations remain correct for them; the existing byte-
  width limitation for other valid non-ASCII text remains unchanged. The vendored UCD increases
  repository size by about 2.2 MiB but introduces no network dependency during configuration,
  building, testing, or fuzzing.
- **Alternatives considered:** Preserve the ADR-047 finite list (rejected because known invisible
  scalar classes remain unescaped); use the implementation table in the tests and fuzzer (rejected
  because a shared omission cannot be detected); read UCD data at fuzz runtime (rejected because
  execution directories are not stable and repeated file I/O adds avoidable overhead); download UCD
  data during builds (rejected because tests must not acquire a network dependency); escape all
  non-ASCII text or all `Mn` scalars (rejected because it makes ordinary internationalized and
  decomposed text needlessly unreadable); or escape all `Cn` scalars (rejected because that requires
  a broader version-specific assignment policy than this boundary needs).

## ADR-064: Amend ADR-056 counter-reset lower bounds

- **Status:** Approved
- **Decision:** This decision amends the counter-delta contract in ADR-056. For a compatible pair
  whose available counter decreases, evidence inspection records a reset observation and adds the
  newer counter value to that counter's lower-bound sum, with the same checked unsigned addition
  used for a positive delta. A decrease indicates that the observed cgroup was recreated during the
  interval `(t1, t2]`; every event represented by the new counter value therefore occurred in that
  interval. A zero delta still reports no observed increment, not absence of events.
- **Limit:** Schema version 1 cannot detect a container restart when a counter does not decrease,
  including `0 -> 0`. Such a restart can hide events recorded by the previous cgroup. Capturing a
  cgroup-directory inode or another generation identity is deferred to a future schema version.
- **Reason:** Returning no contribution for a decreasing counter discards interval evidence that
  the newer cgroup counter directly provides. Counting its value preserves a conservative lower
  bound while retaining reset visibility in the inspection result.
- **Consequence:** `inspect evidence` reports the newer value as part of the lower bound after a
  detected decrease and explains this behavior in its shared event-observation note. Tests cover a
  decrease followed by growth, an undetectable equal-value restart, and overflow while adding the
  newer value.
- **Alternatives considered:** Contribute zero after a decrease (rejected because it discards
  direct interval evidence); calculate a negative delta (rejected because counters are unsigned);
  or invalidate every counter in the pair (rejected because an independent available counter can
  still provide a valid lower bound).

## ADR-065: Amend ADR-057 code-field bounds

- **Status:** Approved
- **Decision:** This decision amends ADR-057. The 4,096-byte schema-v1 input bound also applies to
  `discovery_warnings[].code`, `unavailable_metrics[].code`,
  `assessment.unavailable_evidence[].code`, `assessment.findings[].code`, and
  `assessment.findings[].evidence[].code`. The closed `failure.code` enum remains validated by
  membership and does not receive a separate length bound.
- **Reason:** These artifact-controlled code strings are retained by readers and could otherwise
  evade the same defensive text-size policy applied to the diagnostics and findings that contain
  them. The evidence writer produces short stable codes, so the bound preserves writer output.
- **Consequence:** Readers reject an overlong listed code as `invalid_value` without changing
  schema version 1. Documentation names every bounded field explicitly rather than claiming that
  all free text is bounded. Closed-enum validation for the other code fields is deferred to a
  separate compatibility decision.
- **Alternatives considered:** Treat every present or future text field as bounded (rejected
  because the assertion would become inaccurate as the schema evolves); bound `failure.code` by
  length as well as membership (rejected because its closed enum is already stricter); or reject
  unknown diagnostic and finding codes now (deferred because that compatibility tightening needs a
  separate decision).

## ADR-066: Release truthful signal semantics as version 0.11.0

- **Status:** Approved
- **Decision:** MemOptima's next public release is version `0.11.0`. CMake remains the single
  source of truth for the generated application version, `memoptima --version`, and the
  application version written into new evidence artifacts. The evidence and trend-manifest schema
  versions remain `1`.
- **Reason:** The release establishes truthful schema-v1 cgroup-signal semantics, distinguishes
  current observations, cumulative history, interval lower bounds, and context, and changes the
  related command-line output contracts. It also hardens artifact validation and terminal output
  trust boundaries without beginning schema version 2 or Intelligence work.
- **Consequence:** Release preparation installs the v0.11.0 scope document, records verification
  against the exact release-candidate commit, requires an independent review and owner approval
  before publication, and creates a signed `v0.11.0` tag only after the approved release pull
  request is merged.
- **Alternatives considered:** Ship the new behavior as a patch release (rejected because it
  changes public CLI output and removes public API); begin schema version 2 before release
  (rejected because the approved scope deliberately retains schema version 1); or defer release
  until Intelligence work (rejected because truthful signal semantics are a prerequisite, not an
  Intelligence feature).

## ADR-067: Bound evidence-record resources before DOM construction

- **Status:** Approved
- **Decision:** Evidence schema version 1 remains unchanged. Evidence readers and writers will
  share a resource contract for one JSON Lines record. The contract permits at most
  32 MiB in a serialized record, 4,096 retained containers, 4,096 retained discovery warnings,
  12 unavailable metrics per container, 7 legacy unavailable-evidence candidates, 5 legacy
  findings, 3 evidence items per finding, and 10 members in one JSON object. A SAX node is one
  JSON key or one JSON value, excluding end events. The maximum is 1,048,576 nodes: the largest
  writer-produced shape has approximately 745,500 nodes (4,096 containers at 175 nodes each,
  4,096 warnings at 7 nodes each, and sample overhead), leaving approximately 40 percent headroom.
  The contract also has a maximum decoded string or member-key length and named shared constants
  for every limit. The container-per-sample limit is shared with the two analysis limits that also
  apply per sample. Inspector-wide identity limits and manifest-wide epoch or window limits remain
  intentionally separate.

  A scan retains a deterministic lowest-ID set of 4,096 containers. It increments the existing
  `skipped_container_count` for each additional candidate without reading that candidate's cgroup
  files. A scan retains at most 4,095 ordinary warnings and appends one
  `discovery_warnings_truncated` warning when further warnings occur. Schema-v1 already accepts
  an unknown bounded warning code, so this marker remains readable by v0.11.0 consumers.

  The writer must bound its own text before serialization. The cgroup-v2 mount-root maximum is
  274 bytes. It must be valid UTF-8 and its JSON-escaped systemd Docker path must be at most
  365 bytes; the unescaped relative systemd path is 90 bytes. This bounds container paths and
  generated file-open/read details below the existing 4,096-byte reader limit. Other untrusted
  scanner text can contain invalid UTF-8, so JSON serialization uses nlohmann/json's replacement
  error handler rather than aborting a session. The record budget is measured after this escaping
  and replacement. Each of the seven cgroup metric files is limited to 16 KiB before parsing. The
  scanner retains at most 112 KiB of raw cgroup metric text for its one in-progress container,
  rather than relying on a later JSON limit after reading an unbounded pseudo-file. An oversized
  file is unavailable; its truncated prefix is never parsed.

  The 32 MiB record limit is derived from the largest writer-produced unavailable-metrics shape,
  not from a typical sample. Release measurement of the current serializer gives a fixed 226-byte
  sample record and `1,980 + 17 * P` bytes for each of 4,096 containers, where `P` is the emitted
  cgroup-path length. The 17 path-bearing fields are the container path, 12 unavailable-metric
  diagnostic details, and four distinct deduplicated legacy unavailable-evidence details. At
  `P = 365`, the record is 33,525,986 bytes; at `P = 366`, it is 33,595,618 bytes and exceeds
  32 MiB. This calculation has no discovery warnings: a combination of individually bounded
  containers and warnings can still exceed the record budget. The record budget is therefore an
  independent hard boundary; a combination that cannot fit ends the session rather than causing
  unbounded allocation.

  Release-mode benchmarks validate a peak RSS below 1 GiB for the derived maximum record and
  record elapsed time. Typical artifacts establish only an operational reference. Once scanner
  inputs and collection sizes are bounded, ordinary `dump()` followed by a record-size check is a
  sufficient bounded serializer; a separate streaming serializer is not required. One redundant
  record parse in traversal is removed in the same implementation work so the bounded DOM is not
  multiplied by avoidable reparsing.

  A streaming SAX preflight validates these limits before construction of an `ordered_json` DOM.
  It also becomes the single strict-JSON pass for nesting depth and duplicate-member detection.
  The existing parser callback is not sufficient because discarding a value does not stop parsing.
  A resource rejection uses the existing public validation category `invalid_value` and stable
  detail text; it does not add a public error-enum value.

  Validation diagnostics remain limited to 20 in their existing order, but the collector stops
  allocating new diagnostics once the limit is reached. The writer enforces the same record budget
  incrementally during serialization, rather than after constructing an unbounded temporary
  string. If a sample cannot fit, it closes the session as `failed` with the existing compatible
  `output_size_limit_reached` failure code and a detail that identifies the per-record limit.

  A top-level `std::bad_alloc` catch may translate an otherwise uncaught exception into a runtime
  error, but it is only a final defensive boundary. Correctness depends on the preceding resource
  limits because Linux memory overcommit can invoke the OOM killer before C++ throws `bad_alloc`.
- **Reason:** A 512 MiB aggregate artifact limit does not bound one record or the memory expansion
  of an untrusted JSON DOM. A malicious large array can consume memory while it is parsed and while
  validation diagnostics are accumulated, before post-parse cardinality checks or final diagnostic
  truncation can help. The writer must share the reader's contract so it never emits an artifact
  that a current reader rejects for its own resource limits. The writer previously had no bound on
  its cgroup root, scanner cardinalities, or cgroup metric-file input, so it could produce a
  schema-v1 record that its reader later rejected.
- **Consequence:** Resource-limit enforcement applies uniformly to `inspect`, `trends`, forecast
  commands, and future evidence consumers. Schema-v1 input that exceeds the new hard resource
  boundary is intentionally rejected. The release remains eligible for a patch version only while
  it preserves public enum values, command names, exit codes, and schema-v1 failure-code values;
  adding a public resource-limit enum or a new failure code requires a separately approved minor
  version decision.
- **Alternatives considered:** Retain the 512 MiB aggregate limit as both the artifact and
  per-record limit (rejected because it permits unbounded DOM expansion); cap arrays after DOM
  parsing (rejected because allocations have already occurred); choose limits from typical
  benchmarks (rejected because they do not bound a maximal writer-produced record); add only a
  `bad_alloc` catch (rejected because it cannot reliably run under Linux overcommit); or introduce
  a new public `resource_limit_exceeded` result and a new terminal failure code now (deferred to
  avoid an unnecessary schema/API compatibility break in the security hardening release).

## ADR-068: Amend ADR-067 writer bounding and release as version 0.11.1

- **Status:** Approved
- **Decision:** ADR-068 amends the writer-bounding wording in ADR-067. The writer first builds
  one JSON record with `ordered_json::dump(..., error_handler_t::replace)`, then verifies that the
  serialized record is no larger than 32 MiB before `SamplingJsonlWriter` writes it. The 32 MiB
  limit therefore bounds accepted and written records, not the temporary serialized string. The
  preceding scanner cardinality, path, metric-file, warning, and text limits bound that temporary
  string and its simultaneous JSON DOM; a streaming serializer is not required.

  MemOptima's next public release is version `0.11.1`. CMake remains the single source of truth
  for the generated application version, `memoptima --version`, and the application version in
  new evidence artifacts. The evidence and trend-manifest schema versions remain `1`.

  Version 0.11.1 also makes incomplete live scans explicit without adding a new public warning
  enum value or counter. When the existing `skipped_container_count` is nonzero, live summary
  commands write a terminal-safe warning that at least that many Docker cgroup entries were not
  retained and that displayed results may be incomplete. A single-container command must not state
  that a requested ID is absent when that count is nonzero; it states that the ID was not found
  among retained entries and that its absence cannot be confirmed. The existing `inspect evidence`
  label remains unchanged in 0.11.1. Documentation defines its aggregated count as retained-scan
  loss, not as an exact count of unique containers or of limit-only omissions.

  For release acceptance, the resource benchmark must exercise the combined largest writer shape:
  4,096 retained containers and 4,096 scanner-produced discovery warnings, including a warning
  path with a valid bounded mount root and a control-byte directory name. The benchmark measures
  Release peak RSS and elapsed time while confirming that an oversized sample is not written and
  that the session retains a valid terminal record. Release peak RSS must remain below 1 GiB. A
  measurement above that threshold requires a new decision before release.
- **Reason:** ADR-067 contains contradictory text: it correctly permits ordinary `dump()` followed
  by a size check, but incorrectly also says that the writer enforces the record budget
  incrementally during serialization. The implementation follows the former rule. Its temporary
  allocation can exceed 32 MiB when individually bounded containers and warnings occur together,
  so the release record must not claim otherwise. The previous live behavior could silently retain
  only a subset of scan entries and could report a container as not found even when an incomplete
  scan prevented that conclusion.
- **Consequence:** Version 0.11.1 is a compatibility-preserving resource-hardening patch. Existing
  public enum values, command names, exit codes, schema-v1 failure codes, and schema versions are
  unchanged. A diagnostic warning enum is an extensible set: adding
  `discovery_warnings_truncated` preserves all existing values and is permitted in this patch;
  adding a new public resource-limit error enum or failure code remains a minor-version change.
  The release also documents the intentional public behavioral tightening in
  `EvidenceInputReader::open`: its default maximum line size changes from the former 512 MiB
  artifact budget to the 32 MiB record budget. Callers that require a different reader limit must
  pass it explicitly, subject to downstream record validation.

  Normal stdout remains unchanged for complete scans within the documented resource bounds.
  Conditional stderr diagnostics describe incomplete scans. Hosts with an unsupported cgroup-v2
  mount root, or artifacts from earlier versions with records above the new record or cardinality
  bounds, can now be rejected. Release notes and the evidence-artifact documentation describe
  these conditions and the non-unique meaning of `skipped_container_count`.
- **Alternatives considered:** Implement a streaming serializer (rejected because bounded inputs
  make an ordinary temporary serialization bounded and the added complexity provides no required
  compatibility benefit); claim that the temporary string is bounded by 32 MiB (rejected because
  a combined bounded shape can exceed the accepted-record limit before rejection); add a new
  `container_limit_reached` public warning code and exact limit-only count (deferred because the
  existing aggregate count is intentionally broader and a targeted scanner API belongs with the
  planned v0.12 identity work); or release version 0.12.0 (rejected because the schema, existing
  enum values, command names, exit codes, and failure codes remain stable while the changes harden
  bounded operation).

## ADR-069: Define compatibility policy before 1.0

- **Status:** Approved
- **Decision:** MemOptima distinguishes public contracts from internal implementation before
  version 1.0. Public contracts are installed C++ declarations under
  `include/memoptima/**`, including names, signatures, default arguments, public enum values,
  and documented semantics; command names, arguments, exit statuses, and documented stdout/stderr
  output; evidence-artifact and trend-manifest schema versions, field meanings, validation rules,
  and terminal failure codes; and installed user documentation that defines those contracts.
  Private headers, `src/**` implementation details, class layout where no ABI is promised, test
  helpers, and build internals are not public contracts. MemOptima distributes static libraries
  and does not promise stable ABI before 1.0; consumers must rebuild against a new minor release.

  Before 1.0, a patch release preserves all existing public contracts. It may fix a defect,
  tighten a resource or security boundary, or improve a diagnostic only where the change is
  conservative, documented, and does not add or remove a public enum value, alter a public
  signature or default argument, change a schema version, add a failure code, or change normal
  command output.

  A minor release may intentionally change public API, normal CLI output, or artifact semantics.
  It must record the decision in `DECISIONS.md`, describe migration and compatibility behavior,
  and include release notes.

  Adding any value to a public C++ enum is a minor-release change. It is not treated as generally
  source-compatible: downstream exhaustive switches can fail under warning-as-error builds.
  ADR-068's `discovery_warnings_truncated` addition is a narrow, recorded v0.11.1 exception for
  an extensible schema diagnostic set; it does not establish a general patch-release rule.
  Changing a public default argument is a public API semantic change and requires a minor release.
  ADR-068's `EvidenceInputReader::open` default-limit change is likewise a recorded v0.11.1
  hardening exception.

  Evidence and manifest schemas are versioned contracts. A writer never changes the meaning or
  required shape of an existing schema version. A reader may support older versions explicitly.
  An older reader must reject an unknown newer schema version clearly, rather than guessing.
  Support for a new writer schema and a default-writer-version change require a minor release.

  Every future analysis declares the signals it requires. A manifest may mix artifact schema
  versions when every artifact provides that required signal set. The resulting report identifies
  the schema versions used, subject to the narrow exception in ADR-084.
  An analysis rejects an artifact only when its required signal set is
  unavailable, not merely because the artifact is older.
- **Reason:** v0.11.1 exposed ambiguity around public enum additions and changed default
  arguments. Schema v2, public API corrections, and mixed historical evidence require one explicit
  policy before implementation. Conservative rules avoid silently breaking C++ consumers, shell
  automation, or evidence interchange.
- **Consequence:** v0.12.0 is the correct release for the public API package and schema v2.
  Future patch releases remain narrow and predictable. The existing v0.11.1 exceptions stay
  documented by ADR-068 and are not retroactively reclassified.
- **Alternatives considered:** Treat every public enum addition as a patch-compatible extension
  (rejected because exhaustive downstream switches can break); promise ABI stability immediately
  (rejected because MemOptima is pre-1.0 and distributes static libraries); reject mixed v1/v2
  manifests categorically (rejected because current analyses need only identity,
  `memory.current`, and `memory.max`, which both versions can provide); or leave
  compatibility to release-by-release judgment (rejected because it repeats the v0.11.1
  ambiguity).

## ADR-070: Consolidate typed evidence access and container identity

- **Status:** Approved
- **Decision:** Version 0.12 establishes `memoptima::evidence::ContainerIdentity` as the
  canonical identity value object for evidence consumers. It contains a canonical container
  identifier and the exact cgroup path from the artifact. Equality and ordering use both fields.
  Schema adapters validate and normalize the identifier according to their schema and runtime
  rules before constructing the identity.

  Existing `trends::TrendContainerIdentity` and
  `forecast_evaluation::ContainerIdentity` are replaced by, or source-compatible aliases of,
  `evidence::ContainerIdentity`. This is a v0.12 public API correction under ADR-069.

  The existing public `evidence::ArtifactSink` and `traverse_artifact_beneath` become the
  only typed evidence access path for all evidence consumers. Their record model is expanded to
  carry every schema-v1 signal currently required by `inspect evidence`, `forecast evidence`,
  `trends`, and `forecast evaluate`, including identity, current/high/max memory, and the four
  `memory.events` counters. Artifact consumers must not read `ordered_json` DOM fields
  directly.

  The public traversal interface becomes schema-neutral. Internally, it dispatches to a
  schema-specific adapter after validated schema-version selection. The first refactoring
  implements only the schema-v1 adapter and retains current schema-v1 validation errors and
  behavior. A later schema-v2 adapter emits the same normalized record model where signals are
  common.

  The shared lower evidence layer owns private artifact replay metadata: session start time and
  requested interval; incomplete state; strict identity observation windows; the 4,096-window
  resource bound; comparison of catalog and replay metadata; and safe artifact-relative-path
  handling. `trends` and `forecast evaluate` depend on that lower contract rather than
  duplicating metadata/window logic or depending on each other's private headers.

  This transition does not itself change CLI output. In particular, `forecast evidence`
  continues grouping by ID alone during this refactoring; its later transition to full identity is
  a separately documented v0.12 output-contract change.
- **Reason:** A schema-v2 parser added to today's structure would create independent version
  branches in the inspector, forecast, trends, and evaluator. The existing public stream is the
  correct consolidation point, but it is incomplete. A neutral typed model lets schema-v1 and
  schema-v2 share signals safely and lets analyses declare their actual requirements.
- **Consequence:** The first implementation PR is a schema-v1-only refactoring with unchanged
  existing output and golden tests. It removes direct consumer dependency on JSON DOM structure.
  Schema-v2 becomes an adapter addition rather than a consumer-wide rewrite. Existing long-term
  schema-v1 artifacts remain usable through the same typed stream.
- **Alternatives considered:** Add schema-v2 branches independently to every consumer (rejected
  because validation and semantic handling would drift); create another typed reader beside
  `ArtifactSink` (rejected because the public stream already exists and a second abstraction
  would repeat the same problem); move forecast evaluation under the trends private module
  (rejected because it violates the lower-layer dependency rule); or change `forecast evidence`
  to full identity during the refactoring (deferred because it changes normal CLI row cardinality
  and needs its own explicit output-contract decision).

## ADR-071: Define schema-v2 source diagnostics and memory signals

- **Status:** Approved
- **Decision:** Evidence schema version 2 will preserve the canonical full container identity from
  ADR-070 and represent every collected memory signal in one of three states: a value, not
  exposed, or unavailable. A JSON `null` is never sufficient by itself. Every null signal has
  exactly one explanation: its canonical metric name occurs in `not_exposed_metrics`, or its
  source file occurs in `unavailable_sources`. A signal with a value occurs in neither list.

  The schema-v2 `memory` object contains `current_bytes`, `min_bytes`, `low_bytes`,
  `high_bytes`, `max_bytes`, and `peak_bytes`; hierarchical `events` and local
  `events_local`, each with `low`, `high`, `max`, `oom`, `oom_kill`, and `oom_group_kill`;
  `stat` with `anonymous_bytes`, `file_backed_bytes`, `inactive_file_bytes`,
  `active_file_bytes`, `shmem_bytes`, `file_dirty_bytes`, `file_writeback_bytes`,
  `workingset_refault_anon`, `workingset_refault_file`, and `pgmajfault`; `swap` with
  `current_bytes`, `high_bytes`, `max_bytes`, `peak_bytes`, and `events.high`, `events.max`,
  and `events.fail`; and PSI `some` and `full` measurements. This is 37 individually nullable
  signals. `memory.peak` and `memory.swap.peak` are optional high-watermark signals included in
  schema v2 rather than deferred to another schema version.

  `unavailable_sources` records at most one diagnostic per source file. Its entries contain only
  `source`, a value from a fixed source-name vocabulary; `code`, a value from a fixed diagnostic
  vocabulary; and a path-free `detail` limited to 256 UTF-8 bytes. The cgroup path occurs only in
  the container identity and is never repeated in a source diagnostic. `not_exposed_metrics`
  contains only the fixed canonical metric names above, has no duplicates, and is in the
  depth-first field order declared for the `memory` object. Readers validate all of those
  cross-field rules. An unavailable source is not duplicated, makes every signal from that source
  null, and is the sole explanation for those null signals; a not-exposed metric is the sole
  explanation for its individual null signal.

  `memory.current`, `memory.max`, `memory.events`, and `memory.stat` are required source files.
  Any failure to read or parse a required source, including `ENOENT`, makes that source
  unavailable. The optional source files are `memory.min`, `memory.low`, `memory.high`,
  `memory.peak`, `memory.events.local`, `memory.swap.current`, `memory.swap.high`,
  `memory.swap.max`, `memory.swap.peak`, `memory.swap.events`, and `memory.pressure`.
  `ENOENT` or `EOPNOTSUPP` for an optional source means not exposed only when a read of
  `memory.current` for the same cgroup succeeds in that scan. Otherwise the optional source is
  unavailable. A missing key in a successfully parsed source file means that signal is not
  exposed. Invalid syntax, a duplicate key, or numeric overflow makes the entire source
  unavailable. The scanner must retain the cgroup-directory context for the observation so a
  vanished container is reported conservatively as unavailable rather than as an unsupported
  kernel feature.

  The source vocabulary has at most 15 names and the metric vocabulary has 37 names. The existing
  schema-v1 per-record limits remain the outer resource boundary: 4,096 containers, 4,096
  discovery warnings, 32 MiB serialized input, and 1,048,576 SAX nodes. A measured temporary
  schema-v2 prototype with 4,096 containers, 4,096 warnings, 365-byte cgroup paths, and the
  larger all-sources-unavailable shape serialized to 25,813,166 bytes and 847,889 SAX nodes.
  It leaves 200,687 nodes (about 19 percent) below the SAX limit. The all-not-exposed shape used
  9,240,750 bytes and 569,361 nodes. These measurements include every object/array start, key,
  and scalar value, and exclude end events, matching ADR-067's SAX definition. The implementation
  must repeat this measurement against its final serializer before declaring schema v2 ready.

  Event counters, `workingset_refault_anon`, `workingset_refault_file`, and `pgmajfault` are
  counts, not bytes. The counter-reset and interval lower-bound rules from ADR-056 and ADR-064
  apply to both event sets and to those `memory.stat` counters. `events` remains hierarchical and
  `events_local` remains local; consumers must not assert that they are equal. `swap.events.high`
  is recorded together with `swap.high_bytes`, the boundary whose crossings it counts.
- **Reason:** Schema v1 repeats per-field diagnostic paths, conflates an absent kernel interface
  with a failed observation, and cannot represent local memory events or the source context needed
  for incident analysis. A source-level explanation retains the distinction without repeating a
  potentially long untrusted path for every null field. The fixed vocabularies and reader
  cross-validation make the three-state model unambiguous for `inspect` and future analyses while
  preserving the resource budget established by ADR-067.
- **Consequence:** Schema v2 is a minor-version artifact contract and requires a dedicated
  schema-v2 writer, validator, typed adapter, golden artifacts, and migration documentation. The
  schema-v1 writer and reader behavior remain unchanged. A consumer declares the signals it
  needs under ADR-069 and may use a mixed v1/v2 manifest only when each artifact provides those
  signals. The schema-v2 implementation must not expose a failed optional read as proof that a
  kernel feature is absent.
- **Alternatives considered:** Represent every missing signal with an independent path-bearing
  diagnostic (rejected because it repeats untrusted text and defeats the record budget); interpret
  every missing optional file as not exposed (rejected because a disappearing container produces
  the same `ENOENT`); omit `events.low` or `swap.high_bytes` (rejected because they are needed to
  interpret `memory.low` and `swap.events.high`); omit peak values until a later schema version
  (rejected because optional high-watermarks have small bounded cost and are valuable forensic
  context); or rely on cardinality limits without cross-field validation (rejected because
  consumers would have to infer the meaning of null values).

## ADR-072: Amend ADR-070 forecast-evidence identifier normalization

- **Status:** Approved (recorded after implementation in 2cf2840)
- **Decision:** ADR-072 amends ADR-070's statement that its first typed-stream refactoring does
  not change CLI output. The schema-v1 typed adapter validates a Docker container identifier and
  constructs the canonical `evidence::ContainerIdentity` with lowercase hexadecimal letters.
  `forecast evidence` continues to group observations by container ID alone, but now uses that
  canonical identifier for both grouping and display.

  Consequently, a valid schema-v1 artifact containing uppercase or mixed-case hexadecimal Docker
  IDs displays lowercase IDs. Observations whose IDs differ only by hexadecimal letter case are
  one ID-only forecast group rather than separate groups. This can also change that group's
  observation count and derived forecast when differently cased spellings occur in different
  samples. Existing writers already emit canonical lowercase Docker IDs, so writer-produced
  artifacts and their normal CLI output are unchanged.

  The first typed-stream implementation also adds `traverse_artifact(const std::filesystem::path
  &, ArtifactSink &)`. It preserves the existing user-supplied-path opening semantics of the
  private schema-v1 traversal, including acceptance of a symbolic-link directory component and
  rejection of a symbolic-link final artifact component. `traverse_artifact_beneath` remains the
  stricter trusted-root entry point for a relative artifact path. Both functions feed the same
  schema-neutral typed stream described by ADR-070.
- **Reason:** ADR-070 requires schema adapters to validate and normalize an identifier before
  constructing the canonical identity. Keeping a separate raw spelling solely for `forecast
  evidence` would make the public typed model ambiguous and permanently retain two identities.
  The current private traversal is also the only entry point with the established semantics for a
  command-line artifact path; deriving a root and relative path would unintentionally reject a
  supported symbolic-link directory path.
- **Consequence:** The schema-v1 adapter, `inspect evidence`, and `forecast evidence` share the
  same canonical Docker-ID interpretation. Tests cover uppercase and mixed-case IDs, ID-only
  grouping, a bare artifact filename, and an artifact reached through a symbolic-link directory.
  This is an intentional v0.12 output-contract correction under ADR-069. It does not change the
  evidence schema, terminal failure codes, or the existing safe traversal semantics for callers
  that already use `traverse_artifact_beneath`.
- **Alternatives considered:** Preserve a raw ID spelling beside the canonical identity (rejected
  because it duplicates identity semantics and leaves consumers free to group inconsistently);
  defer canonicalization until the later full-identity forecast change (rejected because the
  typed adapter must already construct a canonical identity); derive a parent directory and
  filename for every user-supplied path (rejected because it changes symbolic-link-directory
  behavior and requires a special case for a bare filename); or alter ADR-070 in place (rejected
  because approved ADRs retain their historical text and later decisions record amendments).

## ADR-073: Move artifact manifests and catalogs to the evidence layer

- **Status:** Approved
- **Decision:** This decision amends ADR-069's definition of a public C++ contract. A public
  contract is a declaration under `include/memoptima/**` exposed through a project target's
  `PUBLIC` or `INTERFACE` include directories, whether a consumer obtains it after installation
  or through `add_subdirectory` or FetchContent. MemOptima does not currently install C++ headers
  or libraries; this definition records the existing target-level contract and does not add an
  installation promise.

  Version 0.12 moves artifact selection and multi-artifact cataloging from `trends` to
  `evidence`. The evidence layer owns `ArtifactManifest`, its parse and load functions,
  parse/load error types, manifest limits, `ArtifactCatalog`, catalog session and observation
  window types, catalog error types, and the catalog-window limit. The new names are:

  | Existing public declaration | Version 0.12 evidence declaration |
  |---|---|
  | `trends::TrendManifest` | `evidence::ArtifactManifest` |
  | `trends::TrendManifestParseError(Code)` | `evidence::ArtifactManifestParseError(Code)` |
  | `trends::TrendManifestLoadError(Code)` | `evidence::ArtifactManifestLoadError(Code)` |
  | `trends::parse_trend_manifest` | `evidence::parse_artifact_manifest` |
  | `trends::load_trend_manifest` | `evidence::load_artifact_manifest` |
  | `trends::kTrendManifestMaximumBytes` | `evidence::kArtifactManifestMaximumBytes` |
  | `trends::kTrendManifestMaximumArtifacts` | `evidence::kArtifactManifestMaximumArtifacts` |
  | `trends::TrendContainerObservationWindow` | `evidence::ArtifactCatalogObservationWindow` |
  | `trends::TrendEvidenceSession` | `evidence::ArtifactCatalogSession` |
  | `trends::TrendEvidenceCatalog` | `evidence::ArtifactCatalog` |
  | `trends::TrendEvidenceCatalogError(Code)` | `evidence::ArtifactCatalogError(Code)` |
  | `trends::kTrendEvidenceCatalogMaximumContainerWindows` | `evidence::kArtifactCatalogMaximumContainerWindows` |
  | `trends::load_trend_evidence_catalog` | `evidence::load_artifact_catalog` |

  Manifest parse and load error enum values, and catalog error enum values, move one-to-one with
  no added or removed values. `trends::analyze_trend_manifest` and
  `forecast_evaluation::evaluate_forecast_manifest` retain their names but take
  `const evidence::ArtifactManifest &`. The old `trends::*` manifest and catalog declarations
  are removed in version 0.12 rather than retained as aliases or deprecated declarations. Release
  notes provide the table above as the C++ API migration path.

  The manifest remains a version-1 artifact-selection format with the existing
  `manifest_version`, JSON grammar, limits, path rules, and validation semantics. Its documented
  filename and CLI terminology remain `trend-manifest-format.md` and `trends analyze`; the same
  format is also accepted by `forecast evaluate`. This decision moves C++ ownership only; it does
  not change the manifest schema or its compatibility version.

  The evidence catalog works only over normalized records delivered by `ArtifactSink`, never over
  raw JSON. It orders sessions by validated start time, rejects overlap for the same strict
  container identity, bounds observation windows at 4,096, and bounds a manifest at 128
  artifacts. These are evidence invariants for every multi-artifact analysis, not trends-only
  rules. `TrendAnalysisErrorCode::catalog_failed` and
  `ForecastEvaluationErrorCode::catalog_failed` remain caller-level results, so existing CLI
  output and diagnostics stay unchanged.

  The module boundary is enforced in both directions: `forecast_evaluation` must not include
  `memoptima/trends/*`, `trends` must not include
  `memoptima/forecast_evaluation/*`, and `evidence` implementation or public headers must not
  include either higher-level module. The implementation adds compile-time marker checks for each
  prohibition. Existing manifest and catalog tests move to `tests/evidence/` without changing
  their cases. Golden CLI tests for `trends analyze` and `forecast evaluate` remain unchanged.
- **Reason:** The shared replay metadata work from ADR-070 removed private implementation
  coupling, but forecast evaluation still consumes a public trends manifest and catalog. Artifact
  selection, safe traversal, temporal ordering, overlap detection, and resource limits describe
  evidence processing rather than trend analysis. Moving the whole contract to the lower layer
  makes the dependency graph accurate before schema-v2 adapters and mixed-version manifests add
  more consumers.
- **Consequence:** This is a version-0.12 public C++ API migration under ADR-069. Downstream
  target consumers replace the removed trends declarations with the evidence declarations in the
  migration table. No CLI command, artifact schema, manifest schema, terminal error text, or
  exit status changes. Schema-v2 writer and reader work remains blocked until ADR-071 is approved.
- **Alternatives considered:** Move only the catalog while retaining `TrendManifest` (rejected
  because forecast evaluation would still depend on a trends public header and constant); retain
  source-compatible trends aliases (rejected because two names would preserve the wrong ownership
  and prolong the migration); rename the manifest file format or increment its version (rejected
  because this refactoring does not alter its JSON contract); or leave cataloging in each consumer
  (rejected because ordering, overlap, resource-bound, and safe-input semantics would drift).

## ADR-074: Amend ADR-071 schema-v2 encoding and collection rules

- **Status:** Approved
- **Decision:** This decision amends ADR-071 before schema-version-2 implementation. The strict
  JSON preflight applies one global maximum of 16 object members to every schema version. It must
  not choose a limit from `schema_version`, because an untrusted JSON object may place that member
  after an arbitrarily large value. Schema-specific validators retain their exact-key rules, so a
  version-1 object with an extra member remains invalid. In schema version 2, `memory` contains 13
  members: six memory limits, `events`, `events_local`, `stat`, `swap`, `psi`,
  `not_exposed_metrics`, and `unavailable_sources`. The global limit leaves three members of
  reserve while the SAX node limit remains the overall resource bound.

  The schema-version-2 unavailable-source diagnostic vocabulary is exactly `not_found`,
  `permission_denied`, `read_failed`, `size_limit_exceeded`, `invalid_syntax`, `duplicate_key`,
  and `numeric_overflow`. `ENOENT` maps to `not_found`; `EACCES` and `EPERM` map to
  `permission_denied`; a configured source-file size limit maps to `size_limit_exceeded`; invalid
  or empty source syntax maps to `invalid_syntax`; duplicate source keys map to `duplicate_key`;
  numeric overflow maps to `numeric_overflow`; and every other read failure maps to `read_failed`.
  An optional-file `ENOENT` or `EOPNOTSUPP` produces no unavailable diagnostic only when it is
  provisionally classified as not exposed under ADR-071.

  Each diagnostic `detail` is the exact canonical ASCII message for its `code`: `not_found` uses
  `The source file was not found.`; `permission_denied` uses `Permission was denied while reading
  the source file.`; `read_failed` uses `The source file could not be read.`;
  `size_limit_exceeded` uses `The source file exceeds the configured size limit.`;
  `invalid_syntax` uses `The source file has invalid syntax.`; `duplicate_key` uses `The source
  file contains a duplicate key.`; and `numeric_overflow` uses `A numeric value in the source
  file exceeds the supported range.` The message contains no path, errno text, control character,
  or other untrusted text, and every message is at most 256 UTF-8 bytes. Readers require the
  exact mapped message; changing a message changes the schema-version-2 format contract.

  `unavailable_sources` is ordered by the fixed source vocabulary. The schema-version-2 source
  vocabulary is ordered as `memory.current`, `memory.min`, `memory.low`, `memory.high`,
  `memory.max`, `memory.peak`, `memory.events`, `memory.events.local`, `memory.stat`,
  `memory.swap.current`, `memory.swap.high`, `memory.swap.max`, `memory.swap.peak`,
  `memory.swap.events`, and `memory.pressure`.

  The JSON string `"max"` is valid only for `memory.min_bytes`, `memory.low_bytes`,
  `memory.high_bytes`, `memory.max_bytes`, `memory.swap.high_bytes`, and
  `memory.swap.max_bytes`. It represents an unlimited limit. The typed stream represents all six
  with the finite-or-unlimited memory-limit type; no current, peak, event, stat, or PSI signal
  accepts `"max"`.

  `memory.psi.some` and `memory.psi.full` are independently nullable atomic measurements. A
  non-null measurement has exactly `avg10_centipercent`, `avg60_centipercent`,
  `avg300_centipercent`, and `total_microseconds`, all canonical decimal strings representing
  unsigned integers. The three averages are percentages in hundredths of one percent and are in
  the inclusive range 0 through 10,000. The total is a cumulative microsecond counter and follows
  the reset and interval lower-bound rules from ADR-056 and ADR-064. A missing `full` line in an
  otherwise successfully parsed
  `memory.pressure` file means only `psi.full` is not exposed; malformed syntax in either line
  makes the entire source unavailable.

  A collector reads `memory.current` first and retains an open cgroup-directory context while it
  reads all other sources. It reads `memory.current` again after the scan. An optional source
  initially classified as not exposed because its file returned `ENOENT` or `EOPNOTSUPP` is only
  provisional. If the final `memory.current` read fails, each such provisional source becomes
  unavailable with the diagnostic code mapped from that final read failure. A missing key from an
  optional source that was successfully read remains not exposed, and a value successfully read
  earlier remains a value; the final check does not discard evidence that was actually observed.

  Schema version 2 replaces the ambiguous sample field `skipped_container_count` with
  `invalid_container_id_entry_count` and `container_limit_omitted_entry_count`. Both count scan
  entries rather than unique containers. The typed `ArtifactSample` API adds both fields as a
  version-0.12 public C++ API extension. Its existing `skipped_container_count` remains and is
  populated for version-2 artifacts as the checked sum of the two new fields, preserving current
  consumer output until a separate decision changes that output contract. A session is entirely
  version 1 or entirely version 2: `session_start`, every `sample`, and `session_end` use the
  same schema version.

  The final schema-version-2 serializer benchmark repeats ADR-071's all-sources-unavailable and
  all-not-exposed measurements with 4,096 containers, 4,096 warnings, 365-byte cgroup paths, and
  the longest canonical diagnostic detail. It records serialized bytes and SAX nodes and must
  remain within the 32 MiB record and 1,048,576-node limits before schema version 2 is released.
- **Reason:** ADR-071 defines the three-state source model but deliberately does not fix every
  wire-level representation. A global preflight limit is required before `schema_version` can be
  trusted. Fixed diagnostic and PSI encodings prevent reader and collector implementations from
  guessing, while the final `memory.current` read distinguishes a genuinely unexposed optional
  interface from an optional file that became absent because its cgroup disappeared. Separate
  scan-entry counts remove a known ambiguity without changing current CLI output prematurely.
- **Consequence:** Schema-version-2 writer, reader, validator, collector, typed adapter, fuzz
  corpus, and benchmarks implement these rules. Schema version 1 remains unchanged. The public
  typed stream gains source-aware three-state signals and the two new scan-entry counters in
  version 0.12. A later CLI-output decision is required before exposing the split counters or
  source-state distinctions in terminal reports.
- **Alternatives considered:** Use a schema-version-specific preflight limit (rejected because
  preflight cannot rely on member order); accept arbitrary bounded diagnostic detail (rejected
  because it would retain untrusted text and make canonical validation impossible); encode PSI
  averages as JSON floating-point values (rejected because rounding and golden-output stability
  would become implementation-dependent); convert every earlier not-exposed decision after a
  failed final current read (rejected because a successfully read source proves its missing key
  or value at that time); or retain one v2 skipped-container count (rejected because it preserves
  two distinct causes under a misleading name).

## ADR-075: Place schema-v2 wire vocabulary in the artifact contract layer

- **Status:** Approved
- **Decision:** Schema-version-2 wire vocabulary belongs in the new public lower-level artifact
  contract layer, under `include/memoptima/artifact/` and namespace `memoptima::artifact`.
  `ArtifactMemorySource`, `ArtifactMemoryMetric`, `ArtifactUnavailableSourceCode`, their
  canonical names and diagnostic details, metric-to-source ownership, and the finite-or-unlimited
  rule move from the evidence schema header into that layer. The layer is a format contract shared
  by schema-v2 writers and readers; it does not perform collection, JSON serialization, JSON
  validation, or analysis.

  The sampling writer and evidence reader may depend on the artifact contract layer. The evidence
  schema header includes it and retains reader-side three-state signal types and validation
  helpers. The Linux collector remains independent of the public artifact contract; its private
  vocabulary is mapped to sampling's private schema-v2 model. Tests lock two complete mappings
  before serialization: each of the 15 source values maps to its canonical source name, and each
  of the seven diagnostic codes maps to its canonical code name and detail. This keeps the
  dependency direction `linux -> sampling -> artifact` and `evidence -> artifact`, without a
  sampling/evidence cycle.
- **Reason:** Schema-v2 writer and reader must use exactly the same names, canonical diagnostic
  details, source ownership, and unlimited-limit rule. Keeping those rules in evidence would make
  sampling depend upward on its reader, while keeping them in sampling would make evidence depend
  on a writer-owned module. A neutral artifact contract represents their actual ownership: the
  stable wire format.
- **Consequence:** This is a version-0.12 module-boundary and public C++ API migration. The
  existing evidence declarations move to the artifact namespace, and downstream target consumers
  update their includes and namespace references. Existing schema-v1 behavior, CLI output, and
  Linux collector behavior remain unchanged. Future schema-v2 serializer, validator, and typed
  stream work use this vocabulary as their single source of truth.
- **Alternatives considered:** Keep the vocabulary in evidence (rejected because the sampling
  writer would depend on a higher-level reader module); put it in sampling (rejected because a
  reader would then depend on a writer-owned module); or let Linux include evidence directly
  (rejected because it reverses the collector's established lower-level dependency direction).

## ADR-076: Expose finalized Linux schema-v2 memory collection

- **Status:** Approved
- **Decision:** The Linux layer exposes a version-0.12 public C++ collection interface under
  `include/memoptima/linux/cgroup_memory_v2_collection.hpp`. It accepts a detected cgroup root
  and a relative cgroup path and returns
  `std::expected<CgroupMemoryV2Collection, CgroupMemoryV2PathError>`. The interface returns
  parsed source and metric states only; it does not expose source-file text, JSON, artifact
  vocabulary types, the collector's fake-reader seam, or overloads used only by tests.

  A returned source is exactly one of available, not exposed, or unavailable with a Linux
  diagnostic code. `provisional_not_exposed` remains an internal collector state and is finalized
  before the public function returns. An unavailable source makes each of its metrics unavailable;
  a not-exposed source makes each of its metrics not exposed; and an available source contains
  only values or individually not-exposed metrics for keys absent from a successfully parsed
  source. Metric-to-source ownership is defined once in the Linux collection contract. Its 15
  source values and seven diagnostic-code values intentionally mirror the artifact vocabulary;
  the sampling layer owns a complete bidirectional mapping test before serialization.

  A relative cgroup path that is empty, absolute, or contains `.` or `..` is a caller error and
  returns `CgroupMemoryV2PathError` without attempting to open a directory or read a source. A
  valid path whose cgroup directory cannot be opened is an observation: the collection returns all
  15 sources unavailable with the diagnostic code mapped from that operation's `errno`. In
  particular, an absent valid directory is represented as `not_found`, not as a path error.

  The Linux implementation owns reading, parsing, and finalization. It retains the ADR-074 rule:
  an optional file initially absent or unsupported becomes not exposed only after the final
  `memory.current` read confirms that the cgroup remains available; otherwise it becomes
  unavailable with the final-read diagnostic. A parser failure makes the whole successfully read
  source unavailable, while an absent key in an otherwise valid source makes only that metric not
  exposed. If the initial `memory.current` read fails, no source enters the provisional state and
  no final current read occurs: every source remains unavailable with the diagnostic code from its
  own attempted read. For example, a permission-denied initial current read and an absent
  `memory.min` file produce `permission_denied` and `not_found` respectively; neither source is
  reported as not exposed.
- **Reason:** Sampling must consume a lower-level public contract, not Linux private headers or
  raw cgroup-file text. Exposing provisional state would force consumers to know collector timing
  rules and would permit a state that the completed collection must never report. Separating caller
  path errors from observations prevents a malformed call from being serialized as false source
  diagnostics. Keeping artifact types out of Linux preserves the dependency direction established
  by ADR-075: Linux maps into sampling, and sampling maps into the artifact wire contract.
- **Consequence:** This is a version-0.12 public C++ API addition governed by ADR-069 and ADR-073.
  The Linux implementation gains a public finalized collection entry point while its fake reader,
  raw collector, parsers, and provisional state remain private `linux::detail` implementation
  details. Sampling can build its private schema-v2 model from this interface and verify complete
  Linux-to-artifact vocabulary mappings without creating a Linux-to-artifact dependency. Existing
  schema-v1 readers, sampling behavior, CLI output, and artifact formats remain unchanged.
- **Alternatives considered:** Let sampling include a private Linux header (rejected because it
  violates the lower-module public-interface boundary); expose raw source contents for sampling to
  parse (rejected because cgroup parsing and finalization are Linux collection rules); expose
  provisional not-exposed state publicly (rejected because it leaks an internal state machine);
  or represent an invalid caller path as all unavailable sources (rejected because no source read
  was attempted and the resulting diagnostics would be false).

## ADR-077: Make schema-v2 typed traversal explicitly opt-in

- **Status:** Approved
- **Decision:** A sink opts into schema version 2 by returning true from
  `ArtifactSink::accepts_schema_v2()`. The default is false. Both traversal entry points reject
  a version-2 session before the first callback to a sink that has not opted in. Existing CLI
  consumers remain on version 1 until a separate decision approves each consumer’s required
  signals and output contract.
- **Reason:** Adding the version-2 adapter must preserve the four existing CLI contracts.
- **Consequence:** The version-0.12 typed stream supports explicit opt-in. Existing commands
  retain their unsupported-schema diagnostics and exit codes.
- **Alternatives considered:** Accepting version 2 in every sink by default would expose
  consumers to records before they had defined how to treat missing signals. A second
  traversal API per schema would duplicate path and lifecycle checks.

## ADR-078: Separate Docker scan-entry counts

- **Status:** Approved
- **Decision:** Append two zero-initialized `std::size_t` fields to the public
  `DockerContainerScanResult` in version 0.12. Count each rejected Docker ID candidate in
  `invalid_container_id_entry_count`. Count each valid candidate outside the retained set
  encountered at capacity in `container_limit_omitted_entry_count`, including a candidate
  that displaces the largest retained ID. A duplicate of a retained ID affects neither count.
  The scanner returns their sum in the existing `skipped_container_count` field.
- **Reason:** ADR-074 needs separate scan-entry counts. Warning truncation and duplicate IDs
  make warning counts and unique container counts unsuitable for reconstructing them.
- **Consequence:** Existing aggregate initializers may omit the trailing fields. Consumers must
  rebuild for the changed layout and update any three-element structured bindings. Selection,
  warning policy, schema-v1 output and CLI behavior remain unchanged. Production schema-v2
  sampling remains a separate integration step.
- **Alternatives considered:** Inferring invalid entries from warnings would undercount
  truncated diagnostics. Replacing the combined count would break existing readers
  and remove the only count available for historical data.

## ADR-079: Select the evidence version once per sampling session

- **Status:** Approved
- **Decision:** Add optional `--schema-version 1|2` to `sample containers`. Omission and
  explicit `1` use the existing version-1 path. Only literal `2` selects version 2. Invalid,
  missing or repeated values are usage errors (exit 2) before output creation. Keep the
  existing success summary and exit codes. The four CLI consumers remain version-1-only.
- **Linux interface:** Add `linux::scan_rootful_docker_containers_v2(environment)` returning
  `std::expected<DockerContainerScanResultV2, CgroupMemoryV2PathError>`. Each retained entry
  carries its Docker ID, absolute cgroup path and finalized `CgroupMemoryV2Collection`.
  The result carries both ADR-078 counts and discovery warnings. Share discovery, ordering,
  duplicate handling and retention with v1. Collect only the selected version after selection.
- **Sampling interface:** Add `sampling::run_sampling_session_v2(configuration, dependencies)`
  with `SamplingSessionDependenciesV2` using the v2 scan result and the same clock, preflight,
  sleep and stop contracts. Keep existing v1 types and functions unchanged. Share scheduling,
  output permissions, limits, terminal reservation and interruption handling. Select matching
  start, sample and end serializers for the whole session, including failures. Reject invalid
  paths and inconsistent collections before writing a sample. Preserve source failures as data.
- **Reason:** The v1 snapshot cannot reconstruct missing v2 signals. Collecting twice would
  mix observations and add work. A default switch would break current CLI readers.
- **Compatibility:** This is a version-0.12 public API and CLI addition. The wire contracts
  remain unchanged. Version-2 artifacts require an opted-in typed sink under ADR-077.
- **Verification:** Test both selectors and invalid options, a fixture-backed scan through
  typed replay, separate counts, partial reads, interruption, limits and v1 regression checks.
- **Alternatives considered:** Making version 2 the default would prevent older readers
  from consuming new sessions. Collecting both versions on every scan would add I/O
  and could produce different observations for the same nominal sample.

## ADR-080: Inspect schema-v2 evidence and report session-wide signal coverage

- **Status:** Approved
- **Decision:** Opt only `inspect evidence <ARTIFACT>` and its C++ entry point
  `inspect_evidence_artifact` into version 2. Keep version-1 output byte-for-byte unchanged.
  Forecasting, trend analysis, evaluation and the standalone parser remain version-1-only.
- **Public C++ contract:** Append `std::uint32_t schema_version{1}` to `ArtifactSessionStart`.
  Populate it from the validated session start, including sessions with no samples. Append an
  optional `schema_v2` field to `EvidenceInspectionSummary`. It is empty for version 1.
  For version 2 it holds the two scan-entry totals and an array indexed by
  `ArtifactMemoryMetric` with three unsigned 64-bit counts per signal. Existing consumers
  must rebuild and update structured bindings that depend on aggregate field counts.
- **CLI contract:** For version 2 replace the skipped-container line with
  `Invalid container ID entries` and `Entries omitted at container limit`. Preserve the
  checked combined count in the C++ summary. Keep the existing identity and event tables.
  Omit the legacy assessment note. Append a `Memory signal coverage (container observations)`
  table with columns `SIGNAL`, `OBSERVED`, `NOT EXPOSED` and `UNAVAILABLE` in vocabulary
  order, before any incomplete-session warning. Include all 37 rows even for an empty session.
- **Counting rules:** Count one state per signal per observed container per sample. A zero
  value or unlimited limit is observed. A missing container contributes no observation.
  Count each PSI measurement as one signal. Keep local events separate from hierarchical
  events. The existing per-container unavailable-sample count still requires current memory
  and hierarchical high, max, oom and oom_kill counters. Preserve interval and reset rules.
  Reject overflow, duplicate identities and invalid artifacts without printing a partial report.
- **Reason:** Session-wide counts use fixed storage and avoid repeating 37 rows for each of
  up to 4,096 identities. Coverage describes the evidence available for analysis, without
  inferring pressure, OOM likelihood or a leak from missing data.
- **Verification:** Compare exact version-1 output and version-2 fixture results. Test empty
  and incomplete sessions, source failures, unexposed metrics, split counts, overflow and
  continued version-2 rejection by the three other CLI consumers.
- **Alternatives considered:** Reporting all 37 signals per identity would multiply
  output by the number of containers. Combining unavailable and not-exposed counts
  would hide the distinction between failed reads and absent metrics.

## ADR-081: Accept schema-v2 evidence for single-artifact memory forecasts

- **Status:** Approved
- **Decision:** In version 0.12, opt the sink used by `forecast evidence <ARTIFACT>` and
  `forecast_evidence_artifact` into schema version 2 under ADR-077. Accept either version for
  a single session. Keep the existing function signature, result types, status vocabulary,
  CLI arguments, output format and exit codes. Preserve version-1 output byte for byte.
  Leave `trends analyze`, `forecast evaluate` and the standalone record parser on version 1.
- **Inputs:** For each container the sink reads exclusively `identity.container_id`,
  `current_memory_bytes` and `maximum_memory`. It never reads `schema_v2_memory`. The typed
  adapter supplies these legacy fields for both versions under ADR-077. Sample order and
  capture timestamps come from the same stream. The entire artifact still undergoes validation.
  This makes equivalent projected inputs yield equivalent forecasts by construction.
- **Eligibility:** The eligibility rules and status precedence of `memory_limit_forecast`
  and the evidence consumer remain unchanged. For context, the current model uses at least
  three observations spanning at least ten seconds, continuous presence, increasing capture
  times, a stable finite maximum, positive fitted growth and a latest value below the limit.
  An unlimited maximum currently yields `not_applicable_unlimited_memory_max`. A later
  missing required value prevents an estimate. Numeric bounds, incomplete-session reporting
  and status precedence remain the responsibility of the existing implementation.
- **Identity:** Retain ADR-072 grouping by lowercase Docker ID alone. In both versions, if
  the same canonical ID appears in two cgroup layouts in one sample, equal projected current
  and maximum observations count once. A difference in either rejects the entire artifact
  without partial output, with the existing line-numbered diagnostic
  `a canonical container ID has conflicting memory observations in one sample.`
  A path change alone does not break continuity. Full ID and path grouping requires the
  separate decision described in ADR-070.
- **Limitations:** The estimate uses `memory.current`, which includes potentially reclaimable
  file cache. Schema-v2 composition signals such as `memory.stat.file_backed_bytes` and
  `memory.stat.inactive_file_bytes` are unused. A working-set adjustment requires a separate
  decision. Time to the configured limit does not predict an OOM event or establish a leak.
- **Format boundary:** The production collector reads `memory.current` and `memory.max` as
  required single-value files. Neither can enter provisional absence or lack an individual
  key, so production sampling never marks either metric as not exposed. The validator
  currently accepts that state in hand-authored artifacts. Any change to its acceptance
  rules belongs to a separate format decision.
- **Verification before merge:** Compare equivalent sessions through the C++ API and CLI.
  Require byte-identical CLI output apart from the artifact path when only optional sources
  (PSI, swap and local events) are unavailable in version 2. Use a hand-authored artifact
  with not-exposed current and maximum metrics and verify the corresponding existing
  unavailable statuses. Cover unavailable required sources, unlimited and changing limits,
  gaps, non-increasing time, duplicates across layouts, incomplete sessions and malformed
  records. Preserve the ADR-077 golden checks for both manifest commands, including exact
  stderr, empty stdout and exit code 1. Run formatting, sanitizer, Release memory-safety
  and CodeQL checks.
- **Alternatives considered:** Reading version-2 signals directly would duplicate the
  adapter’s availability rules. Subtracting file cache would change the forecast model
  and make results incomparable with version-1 forecasts.

## ADR-082: Accept schema-v2 evidence in trend manifests

- **Status:** Approved
- **Scope:** Allow `trends analyze <MANIFEST>` and `analyze_trend_manifest` to consume
  version-1 sessions, version-2 sessions or a mix of the two. Each artifact must use one
  schema version throughout. Keep `manifest_version` at 1. Preserve the manifest grammar,
  trend API, report format, exit codes and version-1 results. Leave `forecast evaluate`,
  `evaluate_forecast_manifest` and the standalone record parser on version 1.
- **Catalog API:** Add `evidence::load_artifact_catalog_v1_v2(const ArtifactManifest &)`
  to the public evidence catalog header with the same return type as
  `load_artifact_catalog` (`std::expected<ArtifactCatalog, ArtifactCatalogError>`).
  Retain the original function and its version-1 rejection behavior. Share the catalog
  implementation internally, passing the selected schema policy to each catalog sink.
  Opt into ADR-077 only for the new entry point and the trend replay sink. The trend
  service calls the new function. Forecast evaluation keeps the original function.
  A distinct name also preserves existing uses that take the address of the original function.
- **Validation and replay:** Validate the entire artifact on both passes, including unused
  optional signals. Preserve descriptor-relative traversal, resource limits, ordering by
  session start and path, overlap rejection and the existing replay metadata comparison.
  A validation, catalog or replay failure produces no partial report. Schema version is
  not part of selection metadata. Replacing a session between passes with another accepted
  version having matching metadata is not detected by that comparison. As today, it does
  not guarantee identical sample values or file contents.
- **Trend semantics:** Use only the typed adapter's existing container fields
  `identity`, `current_memory_bytes` and `maximum_memory`, together with the existing
  session and sample timing and completion data. Preserve strict identity by canonical
  Docker ID and cgroup path. Different paths remain distinct even for equal IDs. A repeated
  strict identity in one sample remains an error. A schema change between sessions alone
  does not break an epoch. Keep continuity, gap handling, rate calculation, time-to-limit
  status precedence and incomplete-session reporting unchanged. For example, unavailable
  current memory interrupts continuity, while an unavailable maximum does not by itself
  prevent a current-memory rate. The analyzer never reads `schema_v2_memory`.
  Rates still include potentially reclaimable file cache. They establish neither a leak
  nor an impending OOM event.
- **Verification before merge:** Compare equivalent all-v1, all-v2 and mixed manifests
  in both chronological version orders through the C++ API and CLI. Require identical
  epochs and byte-identical reports at the same paths. Exercise reversed manifest order,
  ties, cross-version overlap, distinct paths for one ID, duplicate identities, incomplete
  sessions, gaps, non-increasing times, changing and unlimited limits, unavailable and
  hand-authored not-exposed required metrics, and unavailable optional sources. Reject
  mixed versions within a file and malformed optional data in a later artifact without
  partial output. Test both catalog entry points, replay metadata mismatches and existing
  path and resource limits. Preserve the exact ADR-077 stderr, empty stdout and exit code
  1 for `forecast evaluate`, including a valid v1 session followed by a v2 artifact.
  Update the format guides, CLI documentation and release notes with implementation.
  Run formatting, sanitizer, Release memory-safety and CodeQL checks.
- **Alternatives considered:** Enabling version 2 in the original catalog would change
  error precedence for consumers that still reject it during replay. Separate catalogs
  per version would require a second ordering and overlap check across versions.

## ADR-083: Accept schema-v2 evidence in forecast evaluation

- **Status:** Approved
- **Scope:** Allow `forecast evaluate <MANIFEST>` and `evaluate_forecast_manifest` to
  evaluate version-1 and version-2 sessions in any combination. Each artifact must use
  one schema version throughout. This supersedes the evaluation-only restriction in
  ADR-082. Keep `manifest_version` at 1, preserve the manifest grammar, public signatures,
  report types, CLI arguments, exit codes and byte-for-byte version-1 output.
- **Two-pass selection:** Use ADR-082's `evidence::load_artifact_catalog_v1_v2` for
  catalog construction and opt the evaluation replay sink into ADR-077 through
  `accepts_schema_v2()`. Both passes must validate complete records, including unused
  signals. Retain safe path traversal, resource bounds, ordering, overlap rejection and
  replay metadata checks. Fail the whole command without partial output on error.
  Selection metadata excludes schema version and sample values, so a substitution with
  matching metadata can go undetected between passes. Keep `load_artifact_catalog`,
  default sinks and the standalone record parser restricted to version 1.
- **Alternatives considered:**
  - Keeping evaluation on version 1 would preserve the existing rejection behavior but
    prevent users from evaluating version-2 sessions or mixed manifests.
  - Enabling version 2 unconditionally in `load_artifact_catalog` would change the input
    contract for all callers. A caller with a version-1-only replay sink could then
    accept a session during catalog construction and reject it during replay.
  - Reading `schema_v2_memory` directly would require a separate evaluation path for
    version 2. Duplicating ADR-077's handling of unavailable and not-exposed current
    values could yield different epoch closures for equivalent observations.
- **Inputs:** For each container, replay passes only the strict `identity` (canonical
  Docker ID and cgroup path) and `current_memory_bytes` from the ADR-077 projection to
  the analyzer. Preserve requested interval, sample capture times and session completion
  handling. Replay never reads `maximum_memory` or `schema_v2_memory`. A valid unavailable,
  unlimited or changing maximum alone cannot affect evaluation. The model still measures
  `memory.current`, including potentially reclaimable file cache. Evaluating its error
  does not predict an OOM event or establish a leak.
- **Session isolation:** Every session ends its own evaluation epochs, even for the same
  identity at a compatible cadence in the next session. Never pair a forecast origin in
  one artifact with a holdout in another. Keep the existing rolling-origin eligibility,
  retention bounds, horizon selection, time tolerances, metrics and aggregation rules.
  Preserve completed pairs on early epoch closure and the distinction between primary
  status, underlying status and closure reason under ADR-052 and ADR-054. An incomplete
  session still excludes its rows from aggregates, including rows closed before its end.
- **Verification before merge:** Compare all-v1, all-v2 and both mixed chronological
  orders using equivalent projections and reversed manifest order. Require identical
  C++ rows and horizon aggregates and byte-identical CLI reports at the same paths.
  Include enough observations for evaluated origins with nonzero error, plus a case
  where only a later session could provide a holdout. Verify that no such pair forms.
  Cover distinct paths for one ID, cross-version overlap, missing observations,
  non-increasing times, unavailable and hand-authored not-exposed current values,
  incomplete sessions, varying maxima and unavailable optional sources.
  Replace the obsolete evaluation v2 rejection tests with acceptance and failure cases.
  Reject version changes within an artifact and malformed optional data in a later
  artifact with exit code 1, empty stdout and the expected diagnostic. Retain tests for
  version-1-only readers, unsupported versions, replay mismatches, path and resource limits.
  Update the user, manifest, evidence and evaluation guides and release notes. Run
  formatting, static analysis, sanitizer, Release memory-safety and CodeQL checks.

## ADR-084: Preserve the existing manifest reports without schema labels

- **Status:** Approved
- **Context:** ADR-069 requires reports to identify the artifact schema versions used.
  ADR-082 and ADR-083 require byte-identical CLI reports at the same paths for equivalent
  projected inputs. Adding a schema label would make those reports differ even when
  every observation used by the analysis is identical.
- **Decision:** For the version 0.12 human-readable reports produced by
  `trends analyze` and `forecast evaluate` only, waive ADR-069's requirement to display
  artifact schema versions. Keep the existing output for all-v1, all-v2 and mixed
  manifests. The exception does not extend to new analyses or future report formats.
  All other ADR-069 compatibility and signal requirements remain in force.
- **Boundaries:** Retain the required inputs, validation, identity and session rules of
  ADR-082 and ADR-083. Each artifact still uses one schema throughout. Keep the public
  C++ result types, manifest version, writer default, CLI arguments, diagnostics and
  exit codes unchanged. No implementation change is required.
- **Consequences:** Users cannot infer the selected schema versions from either report.
  `manifest_version` describes the selection document. To check the evidence versions,
  run `memoptima inspect evidence <ARTIFACT>` on each selected file and read
  `Schema version`. Preserve the original files with the manifest when reproducibility
  matters. Inspection reads the files at inspection time. It cannot establish which
  versions an earlier analysis consumed if files were replaced.
- **Alternatives considered:**
  - Always list the versions in the report. This makes the report self-contained but
    changes existing v1 output and breaks byte-for-byte equivalence across versions.
  - Label only mixed manifests. This preserves single-version output but leaves its
    version ambiguous and changes the report when equivalent sessions are mixed.
  - Add an opt-in CLI flag. This preserves default output but introduces a new public
    contract and requires a decision on how to track versions across catalog and replay.
- **Verification:** Document the exception and inspection procedure in both
  report guides and the release notes. Retain the existing API and CLI comparisons for
  both single-version cases and both mixed orders. Confirm that inspection identifies
  each version and that a schema change within one artifact still fails without a
  partial manifest report.

## ADR-085: Prepare MemOptima 0.12.0 for release

- **Status:** Approved
- **Decision:** Prepare 0.12.0 as the next minor release after 0.11.1.
  Keep the CMake project version as the single source for the generated application
  version, `memoptima --version` and `application_version` in newly sampled artifacts.
  Changing the application version leaves historical evidence untouched.
- **Reason:** Under ADR-069, the new evidence schema, public C++ migrations and Docker
  ID normalization require a minor release. The release packages the decisions in
  ADR-070 through ADR-084 without introducing further analysis or output changes.
- **Compatibility:** Keep schema 1 as the sampling default. Explicit `--schema-version 2`
  selects schema 2 for the entire session. All four CLI consumers accept both versions.
  A version-1 manifest can select sessions of either version. Preserve strict identity
  for manifest analysis, session isolation for evaluation and canonical ID-only grouping
  for single-artifact forecasts. Retain the ADR-084 report exception. The standalone
  record parser, default typed sink and original catalog entry point remain v1-only.
- **Consequences:** Downstream C++ consumers must rebuild and follow the migration
  guide. Older readers need version-1 artifacts. Add and install `docs/0.12.0-scope.md`,
  link it from the README and finalize `docs/releases/0.12.0-release-notes.md` with
  compatibility instructions and known limitations. Leave the pending factory parameter
  decision separate. This release does not change those signatures or add automatic
  memory management.
- **Candidate verification:** Record the exact candidate commit, environment, commands
  and results in `docs/releases/0.12.0-verification.md`. Verify the installed CLI reports
  `memoptima 0.12.0`, installed documentation links resolve and new default, explicit
  v1 and explicit v2 sessions set `application_version` to `0.12.0` in `session_start`
  and use the expected schema on every record. Exercise historical v1 input, mixed
  manifests and rejection of schema changes within a file. Repeat formatting, GCC and
  Clang sanitizer suites, full Clang-Tidy, Release tests, Valgrind, Docker integration,
  fuzz smoke tests and resource benchmarks, including both ADR-074 serializer shapes.
  Record later documentation-only changes separately and repeat affected checks if
  the candidate changes.
- **Release boundary:** Require green quality checks, an applicable CodeQL result,
  independent review or the documented owner-approved solo-maintainer exception, and
  owner approval before merge. After merge, verify the release tree against the tested
  candidate. Creating a signed `v0.12.0` tag and publishing the release require separate
  owner authorization. Approval of this decision alone authorizes neither action.
- **Alternatives considered:** A 0.11.2 patch would violate ADR-069 and leave downstream
  consumers expecting source compatibility. Making schema 2 the default would strand
  older readers that depend on the existing sampling command. Bundling unrelated public
  factory changes would add a second migration and require a separate API decision.

## ADR-086: Preserve cgroup v2 discovery with empty mount sources on unrelated filesystems

- **Status:** Approved
- **Reason:** In a private Linux mount namespace, mounting tmpfs with an empty source
  produced a `/proc/self/mountinfo` line containing
  `- tmpfs  rw,seclabel,size=1024k,uid=1000,gid=1000,inode64`.
  The two spaces delimit an empty source. Whitespace splitting discards
  that field, so the parser reports too few fields before checking the filesystem
  type. One such line blocks live Docker observation, assessment and sampling even
  when the unified cgroup v2 root is unique and valid.
- **Decision:** Keep the existing separator and minimum left-field checks.
  When the right side has only two nonempty fields, accept it solely for a
  filesystem other than `cgroup2` if the original right side consists of a nonempty
  filesystem type, exactly two ASCII spaces and one nonempty super-options field.
  Ignore that unrelated mount and continue scanning the entire input. Preserve
  existing handling of records with three or more right-side fields.
  For example, accept `- tmpfs  rw` but retain `invalid_format` for `- tmpfs rw`,
  `- cgroup2  rw` and records missing super options. The exception does not apply
  to cgroup2 bind mounts either.
- **Consequences:** An unrelated empty source can no longer mask a missing or
  ambiguous unified root. Preserve the existing root selection, path decoding,
  UTF-8 and size checks, error mapping and diagnostics for rejected records.
  No public API, CLI output format, artifact schema or offline reader changes
  are proposed.
- **Alternatives considered:** Lowering the minimum field count globally would
  accept truncated records. Skipping unrelated filesystems before structural
  validation would hide other malformed lines. Returning at the first valid root
  would miss later conflicting roots. Changing the shared whitespace rules would
  affect fields outside this exception.
- **Verification plan:** Add parser cases with the empty source before and after
  a valid root, repeated unrelated mounts, no root (`cgroup_v2_not_found`) and two
  roots (`ambiguous_cgroup_v2_mount`). Cover ordinary `none`, missing separators,
  short left sides, missing options, a single space, tabs, longer whitespace runs
  and empty sources on cgroup2 roots and bind mounts. Retain the existing parser
  suite. In a private mount namespace, compare tmpfs sources `none` and the empty
  string, confirming the actual mountinfo bytes first. Verify that both cases
  reach the same discovery outcome for single and list observation and assessment,
  and that one-sample collection produces a readable artifact in both cases.

## ADR-087: Retain the public snapshot and sampling factories and forecast result aggregates

- **Status:** Approved
- **Context:** ADR-085 deferred the public parameter question. The four declarations
  have different roles. Only two are factories. Under ADR-069 as amended by ADR-073,
  these headers are public through the project targets even though the CLI install
  does not ship a C++ SDK.
- **Decision:** Keep all four declarations unchanged for 0.12.1. This resolves the
  question deferred in ADR-085 without scheduling a public API migration for 0.13.
  Preserve the existing factory signatures, return types and semantics, and the
  names, order, types and aggregate initialization of both forecast results.
  Use designated initializers when constructing evaluation rows in project code.
- **Factory inputs:**
  - `MemorySnapshot::create` takes four consecutive `std::uint64_t` byte counts.
    The private `Values` type names them only after validation. The parser supplies
    named metrics, but callers can still swap values and pass validation. For example,
    exchanging available RAM and total swap in `(100, 40, 20, 5)` produces another
    valid snapshot. Preserve the checks for positive total RAM, available RAM within
    total RAM and free swap within total swap, in that order.
  - `SamplingEvidenceSample::create` takes seven arguments. Planned offset and
    schedule delay both use milliseconds, separated by the capture timestamp.
    Their order matters even though the durations are not adjacent. The v1 session
    runner supplies distinct named values. Preserve timing, sequence, skipped count
    and ownership of the container and warning vectors.
- **Forecast results:**
  - `MemoryCurrentProjection` returns an availability enum and optional byte count
    from `project_after`. It has no same-type input pair. The two byte arguments of
    `MemoryCurrentForecast::estimate_duration_to` belong to a separate operation
    outside this decision.
  - `ForecastEvaluationRow` has four adjacent optional doubles. The analyzer already
    initializes fields by name. Keep the metrics directly accessible and preserve
    the distinct status, underlying status and closure information (ADR-052 and
    ADR-054). A constructor would remove aggregate initialization, and nesting the
    metrics would change member access and aggregate initialization for consumers.
- **Alternatives and consequences:** Replacing positional factories with parameter
  objects would require callers to migrate. Public aggregates permit positional
  initialization too, so they cannot by themselves prevent swaps. Adding a `create`
  overload preserves ordinary calls but makes expressions such as
  `auto factory = &MemorySnapshot::create;` ambiguous. A separately named factory
  could coexist with the original and avoid that ambiguity, at the cost of another
  public entry point and parallel test coverage. Retaining the current API leaves
  positional mistakes possible but requires no downstream source changes.
- **Reconsideration:** Reopen for a demonstrated call-site defect, a new required
  input or a concrete need to enforce stronger invariants. Evaluate distinct types
  for compile-time separation and a separately named entry point for incremental
  migration. Any public redesign needs its own approved minor-release decision,
  migration examples, compatibility tests and release notes before 1.0.
- **Verification:** Compare public headers with v0.12.0. Check that callers can
  still take both factory addresses with deduced types and that the two results
  remain aggregates. Exercise snapshot validation, sampling timing and serialization,
  projection availability, and evaluation metrics and status handling. This decision
  requires no production, test, CLI, schema or build changes.

## ADR-088: Prepare MemOptima 0.12.1 for release

- **Status:** Approved
- **Decision:** Prepare 0.12.1 as a maintenance release under ADR-069.
  The only production fix since v0.12.0 is ADR-086. An unrelated filesystem
  with an empty mount source can no longer prevent discovery of a valid unified
  cgroup v2 root. Keep the existing rejection of malformed cgroup2 records and
  ambiguous roots. Include the CTest labels, the sampling test correction for
  hosts with active Docker containers, and the documentation updates through PR #109.
- **Compatibility:** Retain the public C++ declarations, including the factories
  and result aggregates covered by ADR-087. Preserve CLI syntax, exit conventions,
  report formats and analysis semantics. Keep schema 1 as the sampling default,
  schema 2 opt-in and version-1 manifests compatible with both. No migration is
  required. Keep the CMake project version as the source for `--version` and
  `session_start.application_version` in newly recorded sessions. Preserve the
  original producer versions in historical evidence and fixtures.
- **Release preparation:** Set the project version to 0.12.1.
  Add `docs/0.12.1-scope.md` and `docs/releases/0.12.1-release-notes.md`, link
  them from the README and verify their installation alongside the 0.12.0 guides.
  Mark the mountinfo and CTest work complete in the roadmap. Keep multi-signal
  analysis and any new public contracts outside this patch.
- **Candidate verification:** In a separate follow-up, record the exact candidate
  commit and tree, environment, commands and results in
  `docs/releases/0.12.1-verification.md`. The earlier 0.12.0-based readiness
  checks do not certify the versioned candidate.
  - Verify the installed CLI reports `memoptima 0.12.1` and documentation links
    resolve. For default, explicit v1 and explicit v2 sessions, check that
    `session_start.application_version` is `0.12.1` and every record carries
    the expected schema version.
  - Compare public headers and all four offline commands against signed v0.12.0.
    Compare stdout, stderr and exit status on identical inputs at identical paths.
    Exercise historical and new sessions with both binaries, mixed manifests
    and rejection of schema changes within a session.
  - Repeat the private mount namespace comparison with ordinary and empty tmpfs
    sources. Confirm discovery, assessment, sampling and artifact inspection.
    Run the sampling and inspection tests with zero, one and two supported
    containers. Verify label coverage and retain unfiltered full test runs.
  - Repeat formatting, GCC and Clang sanitizer suites, full Clang-Tidy, Release
    and installation tests, Valgrind, authorized Docker integration, fuzz smoke
    tests and resource benchmarks including both ADR-074 serializer cases.
- **Release boundary:** Each PR requires green quality checks, applicable CodeQL
  results, independent review or a documented owner-approved solo-maintainer
  exception, and owner approval before merge. Compare the final main tree with
  the tested candidate, account for the verification record and repeat affected
  checks for any other changes. Confirm green Quality and CodeQL results on the
  final commit. Signing and pushing `v0.12.1` and publishing the GitHub release
  require separate owner authorizations. Approval of this ADR grants neither.
- **Alternatives and consequences:** Waiting for 0.13 would delay the discovery
  fix for affected hosts. Bundling new analysis or an API redesign would expand
  the compatibility and migration burden beyond the scope of a patch.

## ADR-089: Add optional multi-signal evidence to memory trends

- **Status:** Approved
- **Scope:** Define the analysis boundary and evidence rules for the 0.13 series.
  Start with descriptive measurements in `trends analyze`. Keep the sampling
  default, both artifact schemas, manifest version 1, inspection, assessment,
  forecast model and forecast evaluation unchanged. No resampling is required.
- **Context:** ADR-082 accepts schema 2 but the trend replay sink forwards only
  strict identity, projected current and maximum, timing and completion context.
  The typed stream already provides `schema_v2_memory` under ADR-077. The legacy
  epoch can span sessions, absent identities and sparse intervals. Reusing its
  endpoints for every signal would imply coverage the evidence does not provide.

### Compatibility and report boundary

Preserve `trends analyze <MANIFEST>` and `analyze_trend_manifest` for existing
callers. Keep the table, ordering, empty result, errors and exit codes for
existing invocations. Extend the ADR-084 schema-label exception into 0.13 only
for the two unchanged reports (default trends and forecast evaluation).
Apply ADR-069 to the new report.

Provide a separate read-only view. The proposed spelling
`trends analyze <MANIFEST> --signals` remains subject to CLI contract approval.
Identify the schema versions actually replayed, even for empty sessions, and
retain a link from each detail to the canonical Docker ID, exact cgroup path
and epoch index. Show the legacy result separately from each signal's value,
unit, support, actual start and end times, session reference, availability and
break reason. Preserve sparse and incomplete evidence flags. Use the existing
exit conventions (0 for successful analysis including unavailable measurements,
1 for analysis or output failure, 2 for invalid usage).

The required inputs are the existing trend inputs. Every additional measurement
is optional. Keep schema-1 observations in the legacy analysis. Mark metrics missing from
the schema-1 projection separately from `not_exposed`, `unavailable` and an
observed zero. Do not recover extra values from raw schema-1 JSON. Equivalent
projected evidence must still give equivalent default results across versions.

### Replay and ownership

- Share ADR-082 catalog validation, session ordering, overlap checks, traversal
  and replay metadata comparison. Read the schema from the replayed session
  start. Matching catalog metadata does not prove identical file contents.
  Validate all records, including unused signals. Never emit partial analysis
  on validation, replay or analyzer failure.
- Keep one authority for epoch transitions in the trends layer. During the
  existing replay, route accepted observations and boundary events to an optional
  accumulator keyed by identity and epoch index. Join by that key before final
  ordering. Do not infer epoch membership from sorted timestamps or replay files
  again. The CLI renders completed results and never interprets raw metrics.
- Preserve the public `TrendObservation`, `TrendEpochResult`, `TrendAnalysis`,
  analyzer calls and service signature. Prefer a separately named service and
  result for the new view so aggregate initializers and function addresses stay
  valid. Keep evidence access through public typed interfaces. Introduce no
  dependency from trends to forecast evaluation or live Linux collectors.
- Keep the existing 4,096 active and 4,096 total epoch limits. Use bounded
  per-epoch state for a fixed signal set, online statistics and last sample
  positions. Avoid retaining samples, diagnostic strings or an unbounded list
  of segments. Use sample ordinals to detect absences without scanning every
  active identity for every sample. Discard optional state on failure.

### Measurement windows

1. Preserve all legacy continuity decisions, including duplicate rejection,
   unavailable current, changed maximum, non-increasing capture time and
   ADR-020 sparse gaps. Missing optional data never ends a legacy epoch.
   Equal IDs at different paths remain distinct. Identical ID and path do
   not prove uninterrupted cgroup lifetime.
2. For each additional gauge, report the latest contiguous run ending at the
   epoch's last eligible observation. Restrict it to one session and one epoch.
   Require consecutive samples containing the identity and an observed value.
   Break on absence, missing sequence, sparse gap or missing metric. Start again
   at the next observed value. A missing final value yields its own reason,
   without falling back to an older rate. Retain the reason the run was cut.
   A session boundary always starts fresh, even between two schema-2 sessions.
3. Derive signed bytes per second for `stat_anonymous_bytes`,
   `stat_file_backed_bytes`, `stat_shmem_bytes` and `swap_current_bytes`.
   Fit an online least-squares line with an intercept against elapsed seconds
   from the first capture in the run. Center byte values before conversion
   to avoid losing small changes on a large baseline. Use signed differences
   without unsigned underflow. Require at least three observations spanning at least ten
   seconds, following ADR-021. Expose the sample count and elapsed time even
   for insufficient support. A finite limit is unnecessary. Keep the original
   epoch-wide `memory.current` rate and time-to-limit calculation intact.
4. For a direct comparison, fit projected current on the same observations as
   each gauge. Never compare slopes from different windows as simultaneous
   evidence. Do not sum these rates or subtract file growth to produce a
   working set. Linux file accounting includes tmpfs and shared memory.
   See the [cgroup v2 memory controller](https://docs.kernel.org/admin-guide/cgroup-v2.html#memory).
5. For each counter, use only the last adjacent pair ending at the same epoch
   endpoint, subject to the same continuity rules. Show both timestamps and
   the interval duration. A pair suffices for an interval delta, even when
   a gauge slope lacks support. For `psi_some` and `psi_full` use the observed
   `total_microseconds` independently. Report the delta and stall percentage
   `100 * delta_us / (elapsed_ms * 1000)`. Do not add some and full or
   difference rolling averages. See [Linux PSI](https://docs.kernel.org/accounting/psi.html).
   Report separate count deltas for `stat_workingset_refault_anon`,
   `stat_workingset_refault_file` and `stat_pgmajfault`.
6. Compare counters before subtraction. A decrease invalidates that pair for
   that metric and establishes a new baseline. Do not compute a delta across
   a missing endpoint. The next observed value starts a fresh baseline.
   A zero delta is valid. Reject nonpositive elapsed time, arithmetic overflow,
   nonfinite results and PSI fractions outside 0 through 100 percent
   for the affected calculation. Never wrap, clamp or invent a zero. Preserve
   valid siblings and distinguish invalid intervals from insufficient history.
   An interval describes only that pair, not pressure throughout a longer fit.

For example, at 0, 5 and 10 seconds, anonymous values of 10, 15 and 20 MiB
support +1 MiB/s. A missing swap value at 5 seconds leaves one usable swap
observation at 10 seconds. A PSI some increase of 250,000 microseconds over
the final five seconds gives 5 percent. A simultaneous full counter decrease
invalidates only that full interval. The legacy epoch remains intact.
If a schema-1 observation follows at 15 seconds with unchanged identity and
limit, the legacy rate continues while the extra signals show no schema-1
projection. The next schema-2 session must build its own support.

### Interpretation, alternatives and approval gates

Keep observations distinct from inferred causes under ADR-022. File growth
alone cannot establish reclaimability or rule out OOM. Swap growth with stalls
cannot establish thrashing. Refaults and major faults do not identify a causal
process. Missing pressure data cannot establish zero pressure. Do not emit
risk labels, recommendations or automatic actions in this measurement step.

A single shared complete-case window would discard available gauges whenever
one optional source failed. Independent windows retain coverage at the cost of
explicit alignment checks. Keeping only the latest run bounds memory but loses
older valid segments and can leave short sessions without rates. A separate
report avoids changing scripts that parse the original table.

Before implementation, obtain owner approval for the concrete service types,
event handoff, CLI grammar, help, output examples, status precedence and
resource budget. Record these contracts and migration guidance in follow-up
decisions. This decision covers architecture and measurement rules only.
Keep JSON, new artifact fields and changes to forecast mathematics outside
this work.

Before adding classification, separately approve aligned input windows,
thresholds, abstention rules and acceptance criteria. Use labeled anonymous,
file-cache, tmpfs, swap-pressure, stable, burst and recreation scenarios.
Measure coverage, false positives, missed cases, detection delay and abstentions
on held-out scenarios before claiming diagnostic accuracy.

### Verification required before release

- Compare legacy stdout, stderr and exit status against signed v0.12.1 at
  identical paths for v1, v2, both mixed orders, empty and invalid inputs.
  Verify unchanged C++ callers, ordering, replay failures and resource limits.
- Exercise irregular timing, two versus three samples, just below and exactly
  ten seconds, decreasing gauges, exact and excessive gap thresholds, empty
  samples, incomplete sessions, optional-source failures, identity changes,
  duplicate observations and mixed v2/v1/v2 continuity.
- Test each missing state, true zero, reset and recovery, large counters near
  the unsigned maximum, out-of-range PSI and independent some/full coverage.
  Compare online slopes with an independent batch fit. Check that the selected
  windows, matched current rates and counter pairs use the stated timestamps.
- Measure peak RSS and runtime against the baseline for maximum identity and
  epoch counts, long streams and repeated gaps. Include report formatting and
  confirm that the default path does not allocate optional per-signal state.

## ADR-090: Define the multi-signal trend service and result contract

- **Status:** Approved
- **Scope:** Specify the C++23 service, result invariants, internal event handoff,
  status precedence and incremental storage budget required by ADR-089. The CLI
  grammar, help, rendering, output examples and diagnostics need a separate
  approved contract before implementation. This decision adds no classification,
  JSON output, evidence fields or forecast changes.
- **Context:** The ADR-034 analyzer owns epoch membership. Its public `observe`
  reports success or failure, without exposing which epoch received a value.
  The replay sink already sees typed signals, but the analyzer sees only the
  legacy projection. Recovering membership from a final timestamp range is
  ambiguous after a clock reversal. A second analysis pass could also observe
  different file contents. Share the transition decision during replay.

### Public entry point and migration

Define the service in namespace `memoptima::trends` in the self-contained public
header `<memoptima/trends/trend_signal_analysis.hpp>`. Under ADR-073, consumers
access this header through the public include directory of the `memoptima_core`
target. The CLI installation continues to omit C++ headers and libraries.
The sole new service is `[[nodiscard]] analyze_trend_signal_manifest`. It takes
one `const evidence::ArtifactManifest &` and returns
`std::expected<TrendSignalAnalysis, TrendAnalysisError>` by value. It uses
the existing error type and has no default arguments or overloads.

Keep `analyze_trend_manifest`, the public analyzer methods, existing aggregates,
enums and semantics unchanged. Existing source callers need no edits. Consumers
opting in include the new header and call the new service explicitly. Rebuild
for the minor release under ADR-069. Document the addition in the release notes.
The default service creates no optional signal accumulator or result storage.

### Owned results and provenance

The following table specifies public aggregate members in declaration
order. Use `std::` for standard types and the existing millisecond UTC
`TrendTimePoint`. All indices below are zero-based except the existing epoch
index and artifact sample sequence, which remain one-based.

| Aggregate | Members in order |
|---|---|
| `TrendSignalAnalysis` | `TrendAnalysisSummary summary`, `vector<TrendSignalSession> sessions`, `vector<TrendSignalEpoch> epochs` |
| `TrendSignalSession` | `size_t manifest_index`, `uint32_t schema_version`, `TrendTimePoint started_at`, `uint64_t requested_interval_ms`, `bool incomplete` |
| `TrendSignalEpoch` | `TrendEpochResult epoch`, `size_t session_index`, `uint32_t sample_sequence`, four `TrendGaugeResult` members `anonymous`, `file_backed`, `shmem`, `swap`, two `TrendPressureResult` members `psi_some`, `psi_full`, three `TrendCounterResult` members `refault_anon`, `refault_file`, `major_faults` |
| `TrendSignalWindow` | `uint64_t observation_count`, `optional<TrendTimePoint> first_at`, `optional<TrendTimePoint> last_at`, `uint64_t elapsed_ms`, `TrendSignalBreak break_reason` |
| `TrendGaugeResult` | `TrendSignalWindow window`, `TrendSignalStatus status`, `optional<double> bytes_per_second`, `TrendSignalStatus current_status`, `optional<double> current_bytes_per_second` |
| `TrendPressureResult` | `TrendSignalWindow window`, `TrendSignalStatus status`, `optional<uint64_t> delta_us`, `optional<double> stall_percent` |
| `TrendCounterResult` | `TrendSignalWindow window`, `TrendSignalStatus status`, `optional<uint64_t> delta_count` |

- Sessions follow catalog replay order, including empty and incomplete sessions.
  `manifest_index` identifies the original `artifact_paths` entry. Match the
  exact stored path, without resolution or filesystem access. For repeated
  equal paths in a directly constructed manifest, consume matching input
  positions in increasing order. Preserve existing manifest validation.
  Take schema version from replay and incompleteness from successful traversal.
- Each epoch owns its legacy result exactly once. Projecting `summary` and
  the ordered `epoch` members must reproduce the existing analysis on identical
  inputs. Sort by strict identity and epoch index. Never zip sorted results
  with insertion-order signal state. No references into the manifest, catalog,
  evidence records or analyzer survive the call.
- `session_index` selects the session in `sessions` containing the epoch's last
  observation with available current. `sample_sequence` identifies that sample.
  All nine windows end there or are empty. A later absence or unavailable
  current cannot move that endpoint. Preserve epoch-wide sparse, incomplete
  and termination metadata independently of the endpoint session's flags.

### Window and value invariants

Map the nine named fields in order to the ADR-089 metrics
`stat_anonymous_bytes`, `stat_file_backed_bytes`, `stat_shmem_bytes`,
`swap_current_bytes`, `psi_some`, `psi_full`, `stat_workingset_refault_anon`,
`stat_workingset_refault_file` and `stat_pgmajfault`. Extract PSI totals only.
Use typed ADR-077 variants. Never infer availability from a numeric sentinel.

- A zero-count window has no timestamps and zero elapsed milliseconds. One
  observation has equal timestamps and zero elapsed time. Otherwise report
  the first and last actual captures and their checked positive difference.
  No window crosses a session or epoch. Keep the latest gauge run and only
  the last counter pair. A reset or invalid pair retains both attempted
  endpoints for inspection but contributes no numeric delta. The next pair
  may start at the latest observed endpoint.
- Each numeric optional is engaged exactly when its corresponding status is
  `available`. PSI returns both numbers together. Zero and negative slopes
  are values. Return finite doubles, exact unsigned count deltas and unrounded
  percentages. Defer formatting to the presentation contract.
- Fit the matched current rate on the gauge's exact support. Both statuses
  agree for missing or insufficient support. Once eligible, evaluate each
  slope independently so a numeric failure in one cannot hide the other.
  The legacy epoch-wide rate is never substituted for a missing matched fit.

### Status precedence and discontinuities

Use two scoped enums, `TrendSignalStatus` and `TrendSignalBreak`, with
underlying type `std::uint8_t`. The lists below define the enumerators in
declaration order. For `TrendSignalStatus`, use the first applicable status
for each calculation after successful validation.

1. `absent_in_v1`, `not_exposed`, `unavailable` describe the endpoint's mutually
   exclusive missing states. Each yields zero support. A schema-1 observation
   still contributes to the legacy epoch.
2. `insufficient_observations` applies below three consecutive observations
   for gauges or two for counters. `insufficient_duration` applies only to
   gauges with enough observations spanning less than 10,000 ms.
3. `counter_reset` applies to a decreasing counter on an otherwise eligible
   pair. `invalid_interval` applies to an invalid elapsed interval or PSI
   fraction outside [0, 100]. `numeric_out_of_range` applies when required
   arithmetic cannot safely produce a representable finite result. Check
   arithmetic before testing a computed fraction. A non-increasing capture
   already starts a new epoch under ADR-034 and cannot form a pair.
4. `available` applies when all checks pass.

`TrendSignalBreak` identifies why support starts where it does. Its values
are `none`, `epoch_start`, `session_change`, `identity_absent`, `sequence_gap`,
`sparse_gap`, `absent_in_v1`, `not_exposed`, `unavailable`. For an empty window
use the endpoint's missing reason. For observed values choose the first
applicable boundary in the order above excluding `none`, then use `none`
if no boundary applies. The last three reasons refer to the immediately
preceding missing metric. Carry a gauge's starting reason through its run.
For counters record a boundary on a single baseline and use `none` for a
tested pair. A reset is a pair status. Never test a pair across a boundary.

For example, after a missing swap endpoint, the next observed swap has one
sample, `insufficient_observations` and the preceding missing reason. Three
consecutive points spanning ten seconds restore both eligible fits, retaining
that reason. PSI totals 900, 100 and 100 microseconds at increasing adjacent
captures yield a reset followed by an available zero delta.

### Internal handoff and atomicity

- Use the existing catalog and replay path. Start an optional session record
  on the typed start event. Advance an ordinal for every accepted sample,
  including empty samples. Supply capture time, sequence and session position.
  Borrow the nine typed signals only for the current observation. The private
  adapter converts them to values or missing states. A missing schema-2
  payload in a schema-2 observation or an unexpected typed value is a replay
  failure. Never downgrade either to `absent_in_v1`. Keep wire parsing and
  filesystem access outside the pure analyzer.
- Factor the existing observation transition into a private operation shared
  by the public analyzer and the opt-in service. On success it identifies any
  closed slot and any receiving slot, whether the latter is new and whether
  this adjacent gap is sparse. A slot is a stable insertion index bound to one
  strict identity and epoch index. Never expose a vector address. An unavailable
  current can close a slot without opening one. A maximum or timestamp break
  can close one and open another in the same event.
- Run existing validation, duplicate checks and capacity checks before
  committing a transition. Update signal state only for an accepted receiving
  slot. Determine gaps from adjacent observations, never from sticky epoch
  quality. Compare sample ordinals within the same session to detect absence.
  Do not scan every epoch per sample. Keep the existing session-end propagation
  of incomplete flags, including previously closed epochs.
- Preserve ADR-035 failure ordering and ADR-082 metadata checks. Report
  `catalog_failed` for catalog errors, `evidence_replay_failed` for traversal
  or metadata failure and `analyzer_failed` for rejected transitions, invalid
  internal associations or exhausted analysis bounds. Preserve the artifact
  path for session failures. Return no partial analysis. Valid ineligible
  measurements remain results. Join slots before the final sort and move
  legacy rows into their owners without a second copy of identity strings.

### Resource limits and verification

Retain 128 manifest entries, 4,096 catalog windows per artifact, 4,096
identities per sample and 4,096 active and total epochs. Budget additional
storage as follows. These are design ceilings to verify, not measurements.

| Incremental storage | Ceiling |
|---|---:|
| Fixed accumulator state per epoch, including matched fits | 2,048 bytes |
| Additional result fields per epoch including padding | 1,024 bytes |
| Session records, lookup indices and shared bookkeeping combined | 64 KiB |

The per-row result cost is the size of `TrendSignalEpoch` minus the size of
its embedded `TrendEpochResult`. Count any excess reserved slots in full.
At 4,096 slots the two per-epoch allowances total 12 MiB. Allow at most
12 MiB plus 64 KiB of additional retained analysis payload even during
finalization. Count reserved capacity, temporary joins and owned allocations.
Avoid per-sample histories, per-epoch path copies and duplicate full result
buffers. Check sizes and capacity bounds before growth. Baseline evidence,
catalog and legacy epoch storage, allocator overhead and CLI formatting are
outside this payload budget. Measure process peak RSS and runtime separately
including formatting. If a target cannot meet the ceilings, revisit the
decision before shipping.

Verify standalone header use, existing function addresses and aggregate
initialization. Compare the projected legacy results with the default service
for v1, v2, mixed, empty and incomplete sessions. Exercise reversed catalog
order, matching timestamps, identity/path changes, slot reordering, missing
current, simultaneous breaks and late replay failures. Cover every status,
window invariant, exact threshold, zero, counter recovery and independently
missing PSI values. Test the last permitted slot and first rejected slot,
long streams with repeated gaps and absence of signal storage by default.
Run the ADR-089 release matrix before release.

### Worked replay example

A manifest lists B then A. A starts first, so `sessions[0].manifest_index`
is 1 and `sessions[1].manifest_index` is 0. A contains three consecutive
schema-2 observations at 0, 5 and 10 seconds. B contains one at 15 seconds
for the same identity and maximum. Both declare a five-second interval.
The one legacy epoch retains four observations and a 15-second window.
The signal row points to session 1, sample 1. Each observed gauge has one
point, zero elapsed milliseconds and `session_change`. Each observed counter
also needs a second point. If B has no observations instead, retain both
sessions but keep the epoch endpoint in session 0 at sample 3.

### Alternatives and consequences

Extending legacy aggregates would affect structured bindings and existing
initializers. Parallel result arrays would allow accidental misalignment.
Owning one legacy row per signal epoch preserves provenance at the cost of a
separate result type. Manifest indices avoid copying paths but callers must
retain the input manifest to resolve them. A public event API would commit
callers to the replay protocol before a second use case exists. Keep it private.

## ADR-091: Define the opt-in trend signals CLI report

- **Status:** Approved
- **Scope:** Specify the 0.13 human-readable view required by ADR-089 and
  ADR-090. Keep ADR-037 as the default. Preserve manifest version 1, evidence
  schemas, the C++ contract, forecast commands and their results. No JSON,
  output file, thresholds, risk labels or actions are introduced.
- **Context:** The current parser treats every single argument after
  `trends analyze` as a path. The default table has one row per epoch and
  uses rounded durations. The nine measurements can have different support
  within that epoch. Adding columns to the default table would obscure the
  difference between epoch-wide and matched rates and break existing output.

### Grammar and help

Accept exactly these forms, with literal case-sensitive tokens and one
positional path argument. Do not split, normalize or reinterpret that argument.

```text
memoptima trends analyze <MANIFEST>
memoptima trends analyze <MANIFEST> --signals
```

- The first form keeps the existing manifest loader, service, table, empty
  message, runtime errors and exit codes. A sole `--signals` after `analyze`
  is a filename, even when it does not exist. The second form recognizes
  the flag only in the final position. In `analyze --signals --signals`
  the first token after `analyze` is the path. Prefer `./--signals` for clarity.
- Reject a leading flag followed by a normal path, an unknown trailing token,
  `--signals=true` after a path, extra operands and repeated flags after a
  path. Do not introduce a general option parser, `--` separator or subcommand
  help. Validate the argument shape before opening any file.
- In global help replace only the trends usage and description lines with
  the following respective lines, preserving their original positions.
  Apply the same help to no arguments, `-h`, `--help` and usage diagnostics.

```text
  memoptima trends analyze <MANIFEST> [--signals]
  trends           Analyze memory trends. Add --signals for per-epoch signal details.
```

This explicitly amends ADR-089 only for the new invocation and the shared
help and trends usage text. Existing valid default analyses keep byte-identical
stdout and stderr on identical inputs at identical paths. Document the new
syntax and the help change in the minor release notes and installed guides.

### Data flow and presentation

Load the manifest once. In signal mode call `analyze_trend_signal_manifest`
once. Render only its completed result. Do not call the legacy service as
well, reopen artifacts, inspect live cgroups or infer availability from
numbers. Reuse the ADR-037 row formatter over the embedded legacy epochs
without materializing a second analysis. Keep all rendering in the CLI layer.

Emit the following sections in order. The examples below fix literal labels,
case, separators and indentation. Use UTF-8, LF line endings, no colors,
terminal-width adaptation or tabs. Only a `path=` line may end in spaces.
Preserve every trailing ASCII space (U+0020) in the escaped cgroup path
and append LF immediately after the value. Never add trailing padding.
End the report with exactly one LF.
Use one empty line between sections and between epoch blocks. Within a block
use single ASCII spaces between fields and no empty lines. The legacy table
alone retains ADR-037 alignment.

1. `Sessions` followed by one line per replayed session in catalog order.
   Show session number, original manifest entry number, replayed schema,
   start time, requested interval in milliseconds and `incomplete=yes|no`.
   Number sessions and entries from **one** for display by adding one to
   the ADR-090 indices. Keep epoch and sample numbers unchanged. Include
   sessions without epochs. Do not print manifest paths, host identifiers,
   source diagnostics or raw input records. A manifest entry number refers
   to its position in the original artifacts array.
2. `Memory trends` followed by the exact default report, including either
   the table or the existing empty-analysis line. Preserve prefix extension,
   full escaped cgroup paths, quality, status and time-to-limit semantics.
   Stop here when no epoch exists. Never fabricate a signal block.
3. `Signal details` followed by one block per table row in the same order.
   The first line gives the one-based row, the same unambiguous ID prefix,
   epoch number, endpoint session and sample. The next line gives the full
   escaped cgroup path. Use the same terminal escaping policy as the table
   and diagnostics (ADR-045, ADR-047 and ADR-063). The row number is local
   to the report. An endpoint session can be complete while its epoch
   contains earlier incomplete evidence.
4. Within each block emit all nine ADR-090 fields in declaration order.
   Use the field names and enum spellings verbatim. Each measurement line
   is followed by a support line indented by two spaces. There is no
   suppression of repeated windows, missing values or observed zeros.

### Numeric and availability rules

- Gauge lines show the signal rate and status, then `matched_current` and
  its independent status. Both refer to the displayed gauge window. Use
  ADR-037 signed IEC rate formatting including positive display zero.
  The legacy table rate remains epoch-wide. Never substitute it for a
  missing matched rate or add the gauges together.
- PSI lines show the exact unsigned microsecond delta, stall percentage
  and status. Render the percentage with two fractional digits, round to
  nearest with ties to even on the supplied double and append `%`. Preserve
  the exact delta even if the percentage rounds to zero. Counter lines
  show the unsigned decimal count delta and status. Use an ASCII decimal
  point, no digit grouping and no locale-dependent unit names.
- Render an absent numeric value as `N/A` without a unit. Render both PSI
  values as `N/A` together when ineligible. Present the ADR-090 statuses
  and break reason independently. Never derive them from rounded text.
- The support line shows observation count, first and last UTC capture,
  elapsed integer milliseconds and break reason. Use
  `YYYY-MM-DDTHH:MM:SS.sssZ` for all timestamps. At zero support use
  `first=N/A last=N/A elapsed_ms=0`. One point repeats its timestamp.
  A reset retains both attempted endpoints. A valid zero delta remains
  numeric. Pressure and count deltas describe only the displayed pair.

### Complete output example

For a manifest containing only `tests/fixtures/forecast_v2.jsonl`, the
expected signal-mode stdout is the following. The constant gauges have zero
slope while matched current grows. Swap and pressure sources are unavailable.

```text
Sessions
session=1 entry=1 schema=2 start=2026-01-01T00:00:00.000Z interval_ms=5000 incomplete=no

Memory trends
CONTAINER ID  CGROUP PATH   EPOCH  SAMPLES  WINDOW  QUALITY           RATE  TIME TO LIMIT  STATUS
aaaaaaaaaaaa  /docker/test      1        3     10s  continuous  +20.00 B/s             5s  available

Signal details
row=1 id=aaaaaaaaaaaa epoch=1 session=1 sample=3
path=/docker/test
anonymous rate=+0.00 B/s status=available matched_current=+20.00 B/s current_status=available
  n=3 first=2026-01-01T00:00:00.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=10000 break=epoch_start
file_backed rate=+0.00 B/s status=available matched_current=+20.00 B/s current_status=available
  n=3 first=2026-01-01T00:00:00.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=10000 break=epoch_start
shmem rate=+0.00 B/s status=available matched_current=+20.00 B/s current_status=available
  n=3 first=2026-01-01T00:00:00.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=10000 break=epoch_start
swap rate=N/A status=unavailable matched_current=N/A current_status=unavailable
  n=0 first=N/A last=N/A elapsed_ms=0 break=unavailable
psi_some delta_us=N/A stall=N/A status=unavailable
  n=0 first=N/A last=N/A elapsed_ms=0 break=unavailable
psi_full delta_us=N/A stall=N/A status=unavailable
  n=0 first=N/A last=N/A elapsed_ms=0 break=unavailable
refault_anon delta_count=0 status=available
  n=2 first=2026-01-01T00:00:05.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=5000 break=none
refault_file delta_count=0 status=available
  n=2 first=2026-01-01T00:00:05.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=5000 break=none
major_faults delta_count=0 status=available
  n=2 first=2026-01-01T00:00:05.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=5000 break=none
```

Additional independent line pairs illustrate a missing schema-1 projection,
the ADR-089 five-second pressure example and a reset.

```text
swap rate=N/A status=absent_in_v1 matched_current=N/A current_status=absent_in_v1
  n=0 first=N/A last=N/A elapsed_ms=0 break=absent_in_v1
psi_some delta_us=250000 stall=5.00% status=available
  n=2 first=2026-01-01T00:00:05.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=5000 break=none
psi_full delta_us=N/A stall=N/A status=counter_reset
  n=2 first=2026-01-01T00:00:05.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=5000 break=none
```

For two empty sessions listed in reverse chronological order, the complete
signal-mode report retains both replayed schemas.

```text
Sessions
session=1 entry=2 schema=1 start=2026-01-01T00:00:00.000Z interval_ms=5000 incomplete=no
session=2 entry=1 schema=2 start=2026-01-01T00:01:00.000Z interval_ms=5000 incomplete=yes

Memory trends
No container observation epochs found in manifest.
```

### Diagnostics and exit codes

- **0:** Write the report to stdout, flush successfully and leave stderr
  empty. This includes schema-1-only, empty, incomplete, sparse and entirely
  unavailable optional evidence when the analysis succeeds.
- **2:** On invalid trends syntax leave stdout empty. Write the following
  line to stderr, then one empty line and the updated global help.

```text
Error: 'trends' requires 'analyze <MANIFEST> [--signals]'.
```

- **1:** Keep the existing runtime error formatter. Use
  `Error: unable to load trend manifest` for loading and parsing and
  `Error: unable to analyze trend manifest` for catalog, replay or analyzer
  failure. Append `: ` and the escaped detail only when nonempty, then LF.
  Keep the existing allocation-failure diagnostic. Emit no help for runtime
  failures. No output precedes successful analysis, even on late failure.
- Check writes and the final flush. On a detected signal-report write failure
  return 1 and write `Error: unable to write trend signal report to standard output.`
  followed by LF to stderr. Keep the existing default table diagnostic.
  Bytes already delivered cannot be recalled. Do not change process-wide
  signal handling or promise atomic delivery after output has started.

### Resource and release checks

Render the session lines and detail blocks incrementally after analysis.
Reuse the bounded legacy table formatting pass. Never buffer all detail
blocks, retain raw records or allocate another signal analysis for display.
Measure formatting overhead, peak RSS and runtime separately from the ADR-090
analysis budget at 128 sessions and 4,096 epochs. Check long escaped paths
and output failure on a full device.

Before release, require byte comparisons of default results and runtime
errors against signed v0.12.1 at identical paths. Test the updated shared
help and usage diagnostics separately. Add golden CLI checks for both
complete examples, schema-1-only and mixed manifests, missing states,
matched-rate divergence, zero and negative rates, small PSI percentages,
resets, sparse and incomplete epochs, identity collisions, hostile terminal
text, invalid options and literal option-like paths. Compare the exact bytes
of `path=` lines for paths differing only by zero, one or two trailing ASCII
spaces. Check that each space is preserved before LF and that no other line
ends in a space. Verify no partial output on late replay failure and check
write and flush errors. Document the
contract in the trend report guide, README, user guide and release notes.

### Alternatives and consequences

A separate command duplicates manifest handling. Appending fields to the
default table changes existing consumers. A single wide matrix hides the
individual windows on narrow terminals. The detail blocks repeat
timestamps and can produce long reports, but each measurement carries its
own evidence. This human-readable layout provides no JSON or stable parsing
interface for automation.

## ADR-092: Prepare MemOptima 0.13.0 for release

- **Status:** Approved
- **Decision:** Prepare a minor release under ADR-069. Relative to signed
  v0.12.1, include the Valgrind test harness correction from PR #112 and
  the optional multi-signal trend analysis defined and delivered in
  PRs #113–120 under ADR-089, ADR-090 and ADR-091. The new public C++
  entry point and CLI option warrant a minor version.
- **Scope:** Release descriptive measurements. The optional report shows
  session provenance, four gauge rates with matched current rates, and
  five pressure and fault measurements. Preserve each signal's support
  and status. Overlapping gauges cannot be added to reconstruct current
  memory. Missing observations cannot establish zero pressure.
- **Roadmap resolution:** Keep controlled scenario testing in the 0.13.0
  release criteria. Assess measured values, timestamps, coverage and
  reasons for unavailable results against known inputs. Move classifier
  coverage, false positives, missed cases, detection delay and abstentions
  to a future classification decision under ADR-089. No classifier exists
  to score in this release. Require separate approval of aligned windows,
  thresholds, abstention rules and held-out acceptance criteria before
  adding one. Make no claims of reclaimability, thrashing or OOM prediction.
  Exclude JSON, recommendations, automated actions and forecast changes.

### Compatibility and migration

Keep schema 1 as the recording default, schema 2 opt-in and manifest
version 1 unchanged. Historical sessions require no conversion or
resampling. Preserve producer versions in existing artifacts and fixtures.
Keep default trend output and existing runtime failures unchanged. Document
the updated global help and trends usage diagnostic. Only a trailing
`--signals` after the manifest enables the report. A lone `--signals`
remains a path. Apply ADR-084 to the default reports and ADR-091 to the
optional view.

Preserve existing C++ callers. Document the additive
`memoptima::trends::analyze_trend_signal_manifest` service and its header
under ADR-090. Consumers must rebuild against the new minor version.
Keep the CLI installation free of SDK headers and libraries under ADR-073.

### Release preparation (planned PR #121)

Update the CMake project version to 0.13.0 as the single
source for `--version` and new session producer versions. Add
`docs/0.13.0-scope.md`, finalize the existing release notes and verify
installation of both alongside the earlier guides. Update the README,
architecture and roadmap to describe the optional service, correct the
published baseline to v0.12.1 and separate measurement and classification
criteria. Distinguish candidate status from publication. Keep the existing
analysis, CLI behavior and artifact contracts intact.

### Candidate acceptance (planned PR #122)

Record the exact candidate commit and tree, environment, commands, results
and limitations in `docs/releases/0.13.0-verification.md`. The readiness
audit at 8ecc9dc used version 0.12.1 and cannot certify the candidate.

- Verify installed documentation links and `memoptima 0.13.0`. Record
  default, explicit v1 and explicit v2 sessions. Check the producer version
  and every record's schema. Replay historical and new sessions with both
  binaries and reject schema changes within a session.
- Repeat the ADR-089–091 verification matrices. Compare default stdout,
  stderr and exit status against signed v0.12.1 at identical paths for all
  four offline commands. Check approved help and usage changes separately.
  Exercise unchanged C++ callers, standalone header use, mixed v2/v1/v2
  continuity, terminal escaping, late failures and output write errors.
- Check slopes against independent batch fits and counter pairs against
  exact deltas. Cover anonymous, file-cache, tmpfs, swap-pressure, stable,
  burst, reset, gap and recreation scenarios. Distinguish synthetic evidence
  from live observations and report any untested cases.
- Verify ADR-090 storage ceilings and absence of optional state on the
  default path. Compare runtime and peak RSS with the baseline at maximum
  identities and epochs, on long streams and across repeated gaps. Measure
  rendering separately with 128 sessions, 4,096 epochs and long escaped
  paths. Check rejection beyond the limits without partial output.
- Repeat formatting, full GCC and Clang sanitizer suites, Clang-Tidy,
  Release, installation, Valgrind, Docker integration and fuzz smoke tests.
  Record unresolved failures or missing evidence before requesting release
  approval.

### Release boundary

Apply the repository review and approval rules to each PR. Require green
quality and applicable CodeQL results, independent review or a documented
owner-approved solo-maintainer exception, and explicit owner approval for
merge. Compare the final main tree with the verified candidate, account for
the verification record and repeat affected checks for any other changes.
Confirm successful Quality and CodeQL runs for the final commit. Signing and
pushing v0.13.0 and publishing the GitHub release require separate owner
authorizations.

### Alternatives and consequences

Waiting for classification would couple delivery of validated measurements
to an unapproved diagnostic model. Shipping measurements first lets operators
inspect the evidence while retaining responsibility for causal interpretation.

## ADR-093: Define the architecture for opt-in versioned JSON reports

- **Status:** Approved
- **Baseline:** MemOptima v0.13.0, commit `ce715f02bf4c567bde7a2b74a204334d22d4b374`.
- **Decision:** Adopt the following architecture for the 0.14.0 target.
  Exact CLI and wire contracts require follow-up decisions before implementation.
  This decision leaves the executable and release version at 0.13.0.

### Context

The roadmap calls for machine-readable results from four offline commands and
one live command. ADR-037 superseded ADR-010, ADR-023 and ADR-024. Their early
JSON proposals have no current contract authority. ADR-042 deferred evaluation
JSON. This decision ends those deferrals for the listed commands while
retaining all existing text reports under ADR-037, ADR-084 and ADR-091.
ADR-069 treats documented CLI output as a public compatibility commitment.

The command handlers already have typed results before formatting. The text
views shorten identifiers, escape paths, round quantities and sometimes use
the same placeholder for different states. Parsing those views would lose
information. The sampling writer produces a sequence of evidence records,
whereas each reporting invocation has one completed result. Neither the
evidence schema nor the manifest defines a report schema.

### Planned command surface

Keep all existing invocations. Add only these exact, case-sensitive forms
after separate approval of grammar, help text and diagnostics.

```text
memoptima inspect evidence <FILE> --format json
memoptima forecast evidence <FILE> --format json
memoptima trends analyze <MANIFEST> --format json
memoptima trends analyze <MANIFEST> --signals --format json
memoptima forecast evaluate <MANIFEST> --format json
memoptima assess containers --format json
```

Omission selects text. Do not introduce a global flag, explicit text selector,
equals syntax, reordered or repeated options, file output, JSON Lines or a
schema-selection option. Keep singular `assess container <FULL_ID>` outside
scope. A path stays positional even if it is literally `--format`, `json`
or `--signals`. For example, `trends analyze --format --signals` remains
a text signal report for the path `--format`. Match complete command shapes
before interpreting a suffix. Reject malformed syntax before opening a file
or touching the live scanner. Document intentional help and usage changes.

### One document and six report kinds

Write exactly one compact UTF-8 JSON object followed by LF on success.
Use four required top-level members in this order.

| Member | Contract |
|---|---|
| `report_kind` | Stable discriminator from the table below. |
| `report_version` | Positive integer, initially 1 for each kind. |
| `application_version` | Version of the reporting executable. |
| `data` | Required object defined by the selected kind and version. |

The pair `(report_kind, report_version)` selects a closed schema. A change to
the envelope affects every kind. A change to one payload affects only that
kind. Never infer the version from the executable, manifest or evidence.
Keep a recorded producer version distinct from the reporting version.
Only emit source metadata established by the selected service.

| Kind | Existing source | Semantics to preserve |
|---|---|---|
| `evidence_inspection` | `EvidenceInspectionSummary` | Producer and schema, completion, identity, compatible intervals, lower bounds, resets and schema-2 coverage of 37 signals. |
| `evidence_forecast` | `EvidenceForecastSummary` | Canonical Docker ID alone, sample counts, incompleteness, forecast status and independent optional rate and time estimate. |
| `trends` | `TrendAnalysis` | Summary, full identity, epoch index, timing, quality, incomplete evidence, rate and time-to-limit statuses. |
| `trend_signals` | `TrendSignalAnalysis` | Same legacy epoch projection plus replay sessions, endpoint references, all nine measurements, their support and matched current rates. |
| `forecast_evaluation` | `ForecastEvaluationReport` | Per-horizon summaries, error metrics, skill, row and evaluated epoch-horizon counts, status counts, row identity, origin count, optional horizon, underlying status and closure reason. |
| `container_assessment` | `ContainerObservationScanResult` and scan endpoints | Live observation window, retained identities, skipped entries and discovery warnings, boundary and evidence states, current and limit readings and cumulative events. |

Reuse one epoch mapping for both trend kinds. Do not join the two outputs
by calling both services. Keep the legacy service free of optional signal
state. Use full canonical IDs and exact paths wherever the service uses both.
Never invent a path for a forecast grouped only by ID. An inspection counter
with no compatible interval has no measurable lower bound. An observed zero
with interval support is a value. A live cumulative counter is not a delta.
Do not infer new risks, diagnoses, forecasts or recommended actions.

### Manifest provenance and evaluation counts

Under ADR-069, `trends`, `trend_signals` and `forecast_evaluation` JSON
reports must identify the artifact schema versions used, including for
single-version manifests. ADR-084 applies only to the existing text
reports. Preserve their output. Collect versions from validated session
starts during the existing analysis replay, including sessions with no
result rows. Never infer them from the manifest version or reopen files
after analysis to reconstruct provenance.

`TrendSignalSession::schema_version` already supplies this information for
`trend_signals`. Neither `TrendAnalysis` nor `ForecastEvaluationReport`
exposes it. Before implementing either affected JSON report, obtain
separate owner approval in a follow-up ADR for the service contract that
will provide these versions. Keep the legacy trend path independent of
signal accumulation.

Preserve the evaluation counts defined by the service under ADR-048.
An origin count does not supply an eligible-forecast denominator.
Do not derive an evaluation coverage ratio from rows or origins.
Any new metric requires a separate decision defining its mathematics
and eligibility rules. Inspection signal coverage remains unchanged.

### Wire rules and compatibility

- Publish a closed JSON Schema and positive and negative fixtures per kind
  and version. Require all documented members, including nullable ones.
  Reject duplicate keys, unknown members, unknown enum values and unknown
  kind/version pairs in conformance tests. Specify mutually exclusive states
  and semantic invariants that schema validation alone cannot express.
- Keep schemas immutable once released. Even adding a member or enum value
  requires a new report version under a closed contract. Before changing the
  emitted version, approve a compatibility and migration plan under ADR-069.
  Consumers should select a known pair or fail explicitly. A patch must not
  silently change the contract. An executable version change alone does not
  advance report versions.
- Use explicit wire tokens, never C++ enum ordinals or translated text.
  Preserve statuses such as unavailable, absent in v1, not exposed, reset
  and unlimited where supported. Use null for missing numeric payloads with
  the corresponding state or a documented contextual reason. Do not infer
  more precise reasons than the source contains. Use empty arrays for empty
  collections. Never substitute zero for missing data.
- Specify units in field names. Encode exact integers whose contract can
  exceed the interoperable 53-bit range as canonical decimal strings over
  their entire domain, even for small values. Use JSON integers for bounded
  indices, versions and counts within that range. Freeze the choice per field
  independently of host word size. Floating metrics use finite JSON numbers
  with locale-independent round-trip precision. Normalize negative zero.
  Preserve valid negative growth, bias and skill. Reject unexpected nonfinite
  values before output. Do not let a serializer silently convert them to null.
- Preserve the precision and UTC meaning of timestamps. Keep fixed key order
  and explicit ordering for every array. Reuse service order when contractual.
  Define ordering for maps, warnings and ties before implementation.
  Promise repeatable bytes for identical typed results from the same build.
  Live scans may differ. Consumers must not depend on object member order.
- Use JSON escaping once. Escape terminal controls and directional formatting
  characters in the encoded output without changing decoded Unicode. Never
  feed terminal-escaped paths to the JSON encoder. For fields that may contain
  arbitrary Linux bytes, use a tagged lossless representation with UTF-8
  text when valid and lowercase hexadecimal bytes otherwise. Distinguish a
  literal backslash escape from a control character. Avoid lossy replacement,
  implicit normalization and unnecessary absolute paths. Document that full
  identifiers and paths can disclose local details.

### Architecture and failure boundary

Keep command selection, result adapters and serialization private to
`memoptima_cli_support`. Reuse existing public results for measurements.
Keep JSON types out of public headers, analyzers, collectors and evidence
readers. This decision authorizes no public API changes. No new evidence
field, manifest version, analysis pass or runtime dependency is required.
If using the existing pinned JSON library, declare
its private CLI dependency explicitly and keep implicit conversions disabled.
The current private dependency of `memoptima_core` does not export a JSON
interface. The strict input parser cannot establish output correctness.

For each invocation, parse once, execute the existing service once, then
choose the renderer. Preserve the service's catalog and replay passes.
Capture the live window once and reuse the same scan for warning and data
output. Preserve existing stderr diagnostics and warning behavior. Include
structured warning evidence in the live payload even when no rows survive.
Do not parse prose to recover metrics or repeat a live scan for serialization.

Use a single traversal routine with a counting/validation sink followed by
a bounded output sink over the same immutable result. Validate every field,
size addition and representation before writing. Reserve required scratch
before emission and avoid fallible per-row heap growth during the second
pass. Avoid a full report DOM, a second result collection and a complete
serialized buffer. A per-row DOM also needs a measured allocation strategy
before adoption. Never truncate or drop rows to fit a limit.

| Outcome | stdout | stderr and process outcome |
|---|---|---|
| Valid result, including empty or ineligible | One complete document | Exit 0. Live warnings may accompany success. |
| Usage failure | Empty | Text diagnostic and exit 2. |
| Service, validation or size failure before emission | Empty | Text diagnostic and exit 1. |
| Detected write or flush failure | Possibly a prefix | Text diagnostic and exit 1. Consumers discard stdout. |

Check writes and final flush for every JSON command. Never append a JSON
error or retry a partial document. Require a successful process exit and a
complete document before consumption. Account separately for process
termination by SIGPIPE in the CLI decision. Do not promise transactional
stdout or alter process-wide signal handling implicitly.

### Resource and verification gates

Keep all existing input and result limits. Define an encoded byte ceiling
including LF, per-field expansion bounds and a separate scratch budget
before implementing each writer. Prove the bound for supported results or
obtain explicit approval for any new rejection. Never inherit a sampling
record limit by analogy. In the 0.13.0 verification the optional text report
already reached 40,520,953 bytes. This is a workload reference, not a JSON
size estimate. Four horizons across 4,096 evaluation epochs can produce
16,384 rows. Repeated paths and escaping must enter the estimate.

Require the following evidence before release.

1. Compare default stdout, stderr and status against signed v0.13.0 at
   identical paths. Isolate approved help and usage changes. Use fixed
   scan results for byte comparisons and test live behavior separately.
2. Check exact bytes, independent strict decoding, schemas and semantic
   equality with typed results for all six kinds. Include v1, v2, both
   mixed orders, incomplete and empty inputs, ID collisions, sparse epochs,
   resets, unavailable measurements, zero counters, unlimited limits and
   negative skill. Verify schema provenance for all three manifest report
   kinds, including sessions that contribute no rows. Compare evaluation
   counts directly with the service result.
   Exercise 2^53 boundaries, uint64 maximum, precision,
   nonfinite injection, hostile paths, invalid UTF-8 and non-default locales.
3. Exercise literal option-like paths, malformed flags, success with live
   warnings, late replay failure, allocation and size failures, immediate
   and deferred write errors, full devices and closed pipes. Verify that
   the two serialization passes never reread input or rescan containers.
4. Measure bytes, elapsed time, scratch use and peak RSS for all kinds at
   their limits. Exercise 128 sessions, 4,096 epochs, long escaped paths,
   maximum evaluation rows and empty scans with skipped entries. Confirm
   unchanged default allocation behavior and run the existing quality gates.

### Alternatives and approval sequence

A universal row type would blur identity and measurement semantics.
A single optional signals field would allow confusing missing signal data
with a request for legacy trends. Separate kinds permit independent
validation while sharing one epoch projection. Streaming JSON Lines would
need a terminal completeness protocol. A buffered document simplifies
preflight at the cost of retaining the entire output. Two traversals trade
CPU time for bounded storage and early detection of invalid results.

1. PR #123 records only the owner-approved architecture. Keep the roadmap
   target provisional and leave the executable at 0.13.0.
2. Propose the shared wire contract, schema dialect, validation tooling,
   precise CLI grammar, diagnostics, help and process behavior. Resolve
   escaping, number formatting and resource ceilings with worked examples.
3. Approve command-specific schemas and fixtures before their implementation.
   Start with evidence forecast to exercise the smallest result and status
   mapping. Follow with inspection, both trend views, evaluation and live
   assessment. Require a separate decision for missing service data that
   would change a public type or module boundary.
4. Implement approved slices sequentially. Document each public change and
   validate all five commands before preparing the 0.14.0 release decision.

## ADR-094: Specify the shared JSON report and CLI contract

- **Status:** Approved
- **Baseline:** `fbda1aba5d6fbb6140d2e60a45984fcdc6741831`, following ADR-093.
- **Scope:** Shared rules for the first report versions targeted for 0.14.0.
  The executable remains at 0.13.0. No implementation, release, service
  change or command-specific payload is authorized by this decision.

### Decision boundary

ADR-093 selects six report kinds. This decision specifies how a caller
requests one, how a producer encodes it and how to verify it. Each kind
still needs an approved field table, closed schema, examples, invariants
and size proof before implementation. Keep the existing evidence and
manifest contracts independent under ADR-069. Reporting does not change
sampling, identity, eligibility, forecast mathematics or live policy.

### Command selection and compatibility

Match exact argv tokens within the selected command handler. The following
are the replacement lines in the shared help, in existing order.
Keep the intervening singular assessment line unchanged.

```text
  memoptima assess containers [--format json]
  memoptima assess container <FULL_ID>
  memoptima inspect evidence <FILE> [--format json]
  memoptima forecast evidence <FILE> [--format json]
  memoptima forecast evaluate <MANIFEST> [--format json]
  memoptima trends analyze <MANIFEST> [--signals] [--format json]
```

Append this line after the last existing option description.

```text
  --format json    Write one JSON report for the commands marked above.
```

Omission selects text. Each bracketed group is optional as a whole,
appears at most once and must occupy the indicated position. Match the
entire argument list before any filesystem access or scan. Preserve the
positional path verbatim. No global option stripping, `--` separator,
equals form, case folding, explicit `text` value or automatic selection
from a pipe or environment variable. Keep every other command unchanged.

| Arguments after `memoptima` | Selected action |
|---|---|
| `forecast evidence --format` | Text, file named `--format` |
| `forecast evidence --format json` | Usage error, no complete suffix after the path |
| `forecast evidence --format --format json` | JSON, file named `--format` |
| `trends analyze --signals --format json` | `trends` JSON, manifest named `--signals` |
| `trends analyze --format --signals` | Signal text, manifest named `--format` |
| `trends analyze m --signals --format json` | `trend_signals` JSON |
| `trends analyze m --format json --signals` | Usage error |
| `assess containers --format json` | `container_assessment` JSON |
| `assess container ID --format json` | Usage error |

Preserve existing error routing for invocations that do not match a
new form. Retain the current command-specific prefixes and replace
only their usage descriptions as shown below. Each line ends with two
LF bytes followed by the updated shared help on stderr.

```text
Error: 'assess' requires 'containers [--format json]' or 'container <FULL_ID>'.
Error: 'inspect' requires 'evidence <FILE> [--format json]'.
Error: 'forecast' requires 'evidence <FILE> [--format json]' or 'evaluate <MANIFEST> [--format json]'.
Error: 'trends' requires 'analyze <MANIFEST> [--signals] [--format json]'.
```

For an invalid tail after `assess containers` or `inspect evidence`,
use the corresponding command-specific message above in place of
`Error: expected at most one option.`. Preserve the existing generic
fallback for unrelated forms. Preserve validation of a singular container
ID in its existing argument position. Golden tests must account for shared
help wherever printed, including no arguments, help aliases and errors
from unrelated commands. No changes to successful text reports.

### Envelope and schema registry

Emit one compact UTF-8 object with no BOM, exactly one final LF and no
other framing. In producer order the only top-level members follow.

| Member | Required representation |
|---|---|
| `report_kind` | Exact string from the registry |
| `report_version` | JSON integer token `1` for every initial schema |
| `application_version` | Reporting executable's version from `memoptima::version()`, without the program name or tag prefix |
| `data` | Closed object defined by the selected payload decision |

| Kind | Source command | Additional decision dependency |
|---|---|---|
| `evidence_forecast` | `forecast evidence` | Prove aggregate ID bound across the entire artifact |
| `evidence_inspection` | `inspect evidence` | Specify v1 and v2 coverage and event lower bounds |
| `trends` | `trends analyze` | Approve replay provenance service contract |
| `trend_signals` | `trends analyze --signals` | Reuse the legacy epoch mapping and existing session metadata |
| `forecast_evaluation` | `forecast evaluate` | Approve replay provenance service contract and row invariants |
| `container_assessment` | `assess containers` | Specify scan endpoints, warning order and byte-valued paths |

Use one self-contained JSON Schema Draft 2020-12 document per pair
at `docs/schemas/reports/<report_kind>/v<report_version>.schema.json`.
Declare the dialect and use local `$defs` references only. Pin the kind
and version with `const`. Require every member, including nullable ones.
Close each object with `additionalProperties: false` using complete object
branches. For alternatives, use mutually exclusive branches with explicit
discriminators. No remote resolution or unconstrained extension object.
Ship the exact same schema files with the CLI documentation and compare
installed bytes with the sources. The runtime never reads these schemas.

Dispatch on the exact pair. Reject unknown pairs even if the remaining
shape appears familiar. A released pair is immutable. A changed field,
unit, nullability rule, ordering contract or enum domain needs a new
version and a migration decision. A shared envelope change advances every
affected kind. A producer version bump alone does not. No negotiation,
fallback to text or automatic up-conversion.

### Scalar and ordering rules

1. Encode Boolean values as `true` and `false`. Preserve measured zero.
   On absence, use `null` with a source-backed state or documented
   contextual reason. A finite limit, unlimited limit and failed read
   must remain distinguishable. Use `[]` for an empty collection.
   Require explicit enum mappings independent of C++ declaration order.
2. Use bare decimal integers only where the entire approved field domain
   lies in [−9007199254740991, 9007199254740991]. No leading plus, exponent,
   fractional part, extra leading zero or negative zero. For wider exact
   domains use decimal strings throughout, including `"0"`. Apply the same
   lexical rules and check the actual signed or unsigned bounds. For
   uint64 the last accepted value is `"18446744073709551615"`. Reject
   `"18446744073709551616"`. Never change type at a value threshold.
3. For finite binary64 metrics use the shortest round-tripping general
   representation from `std::to_chars` with `std::chars_format::general`
   and no precision argument. Use lowercase `e` for exponents. Normalize
   both zero signs to `0`. Integral-looking numbers are valid metrics.
   Keep formatting independent of caller locale.
   Reject NaN and infinity in a populated metric during preflight.
   Preserve unavailable statuses already produced by the service.
4. Put units in field names, for example `_bytes`, `_ms`, `_us`,
   `_bytes_per_second` and `_percent`. No binary unit scaling or display
   rounding. Keep ratios distinct from percentages. Encode artifact and
   trend UTC instants as `YYYY-MM-DDTHH:MM:SS.sssZ`. Validate calendar
   values. Keep both live scan endpoints even if equal. Their precision
   requires approval with the live payload. Never parse formatted text.
5. The producer follows the specified object order with no insignificant
   whitespace. Consumers select members by name. Fix array order in each
   payload decision, including ties. Use service order where contractual,
   numeric horizon order, replay order for sessions and ascending unsigned
   original bytes for path tie-breaks. Never order by escaped text, host
   locale, hash iteration or shortened IDs. Freeze map order explicitly.
   Require byte equality for identical results from the same build.
   Across toolchains check decoded numerical equality and field semantics.

### Lossless strings

Emit ASCII-safe JSON strings. Escape double quote and backslash as `\"`
and `\\`. Leave other printable ASCII, including slash, unchanged. Escape
all remaining scalar values as `\uXXXX` with uppercase hex digits and
surrogate pairs for supplementary scalars. Thus LF becomes `\u000A`
and the two literal bytes backslash and n become `\\n`. Preserve spaces,
normalization form and embedded NUL when allowed by the source domain.
Never emit lone surrogates or apply terminal escaping first.

Use ordinary strings for guaranteed Unicode. For any field that permits
arbitrary bytes, always use the same two-member object. Choose the first
form for well-formed UTF-8 and the second only for invalid UTF-8. Encode
the entire original byte sequence, including valid portions, in the latter.

```json
{"encoding":"utf8","value":"/docker/a\u000Ab"}
```

```json
{"encoding":"hex","value":"2f646f636b65722fff"}
```

Hex must contain an even number of lowercase digits. Round-trip the
original bytes in tests. No replacement characters for malformed input.
Do not add raw host paths just to populate metadata. Consumers displaying
decoded strings must still protect their terminals.

### Provenance and semantics

For all three manifest report kinds reserve `data.artifact_schema_versions`
as the sorted unique array of positive schema integers actually consumed
during validated replay. Current examples are `[1]`, `[2]` and `[1,2]`.
Include sessions without rows. Never synthesize a default for an empty
result. An empty set represents zero replayed sessions only if that input
is valid under the manifest contract. Preserve per-session versions and
manifest indices for `trend_signals` in addition to this set.

Check the set against replayed session starts. Catalog metadata, the
writer default, the manifest version and a later inspection cannot replace
this evidence. ADR-084 still applies only to the existing text reports.
A separate approved service decision must expose the needed metadata for
`trends` and `forecast_evaluation` before either JSON implementation.
Do not invoke signal analysis to supply metadata for legacy trends.
Preserve existing evaluation counts without inventing a coverage ratio.
Keep the single-artifact producer and schema fields limited to information
available to each source service. Live assessment has no artifact version.

### Output lifecycle and errors

Keep a private CLI renderer for each kind and shared scalar encoders.
The service completes first. Run the same traversal against a checked
counting sink and then a bounded output sink over the same immutable
result. Prepare any ordering indexes and reserve scratch before output.
Preflight validates states, ranges, timestamps, text and total bytes.
During emission require the counted length, including LF, to match.
Check writes and final flush even where the existing text path does not.
No result-sized DOM, output-sized temporary, file spooling, input reread,
second scan or second analysis. If a library is used privately, retain
disabled implicit conversions and verify its exact escaping and numeric
behavior. Do not equate its default dump policy with this contract.

| Condition | Exit | stdout |
|---|---:|---|
| Valid, empty, incomplete or ineligible report accepted by the service | 0 | One complete document |
| Usage failure | 2 | Empty |
| Input, service or preflight failure | 1 | Empty |
| Detected write, flush or emission consistency failure | 1 | May contain bytes, including a complete-looking document |

Use existing text diagnostics for input, service and allocation failures.
Use the following fixed stderr lines for new failures, each followed by LF.
Do not include untrusted field contents.

```text
Error: unable to encode JSON report.
Error: JSON report exceeds the encoded byte limit.
Error: unable to write JSON report to standard output.
```

Report the first detected error in traversal order. Invalid values use
the first line. Checked size overflow or limit excess uses the second.
Output failure uses the third. Stop on failure and never append a second
document. Preserve live scan warnings on stderr, including on successful
empty scans, and carry structured warning evidence in the live payload.
Diagnostics are best effort when stderr itself fails.

Leave inherited SIGPIPE behavior unchanged. The default disposition can
terminate a process before a diagnostic or normal exit. If the caller
ignores SIGPIPE, check the resulting stream failure and return 1. Test
both dispositions in child processes. Require a successful producer exit
and a complete valid document. Consumers must discard output otherwise.
Do not promise recovery from external termination or Linux OOM kill.

### Resource accounting and gates

Use a checked 64-bit byte count including keys, delimiters, escaping,
object tags and LF. Before adding `n` require `n <= limit - used` with
`used <= limit`. Check multiplication before evaluating products.
Do not narrow the total to `size_t` or a stream write length.
Emit in bounded chunks. A ceiling is a validation bound, never a request
to allocate that many bytes.

Shared writer limits are a 64 KiB output chunk and 256 KiB
total additional workspace per invocation, including the chunk, indices,
temporary conversions and writer-owned buffers on stack and heap.
Existing typed results, service state and standard stream internals are
outside this allowance. Measure peak RSS separately. An array of 16,384
eight-byte indices alone costs 128 KiB. Prefer existing deterministic
order where possible. If a payload needs more workspace, revisit the
decision before implementation.

For each kind require a documented maximum encoded length derived from
its closed fields and cardinalities. Count a UTF-8 string of B bytes as
at most `2 + 6*B` bytes including quotes. Hex needs `2 + 2*B` plus wrapper
syntax. A 4,096-byte path may therefore cost 24,578 bytes in the first
case. Repeating it 16,384 times costs 402,685,952 bytes before other
fields. A blanket 32 MiB record cap would reject legitimate workloads.

| Kind | Inputs to the required size proof |
|---|---|
| `evidence_inspection` | 4,096 identities, event summaries, 37 coverage entries for v2, metadata and source path |
| `evidence_forecast` | Distinct canonical IDs over the whole artifact, status tokens, optionals and source path |
| `trends` | 4,096 epochs, identities and summary |
| `trend_signals` | Legacy projection, up to 128 sessions, nine measurements and endpoint references per epoch |
| `forecast_evaluation` | Up to 16,384 rows for four CLI horizons, repeated identities and horizon summaries |
| `container_assessment` | Up to 4,096 retained containers and 4,096 warnings, live byte fields and scan endpoints |

Inspection's identity limit cannot be applied to artifact forecasts.
With the existing 512 MiB input budget, every distinct forecast ID
requires at least 64 physical bytes in a validated container record.
This gives a deliberately loose upper bound of 8,388,608 IDs before
accounting for other mandatory fields. It is not a new service limit.
Tighten it in the forecast decision. Budget live paths and warnings from
scanner contracts separately from artifact field limits.

Freeze each numeric output ceiling with its payload decision. In addition
to fixed fields, account for every repeated member and enclosing object.
If no defensible bound exists, resolve that gap before approval. Do not
silently reject a previously supported result, truncate data or weaken a
reader limit. Test exact limits and one-byte excess with a counting sink
and reduced test limits, without allocating giant documents.

### Verification contract

Use a separate test-only Python environment with `jsonschema` 4.23.0
and Draft 2020-12 as the validation baseline. Pin transitive
dependencies and hashes before introducing the CI job. No Python or
schema validator dependency in the installed executable. Keep validation
offline once dependencies are provisioned.

1. Check raw bytes first. Verify exact framing, escape spelling, numeric
   tokens, member order and repeated output against golden files. Reject
   duplicate keys after unescaping, invalid Unicode, nonfinite constants
   and trailing data before conversion to a normal dictionary. Do not
   silently accept `1.0` or `1e0` as a version token.
2. Validate each schema against its dialect and each valid fixture against
   exactly one registered pair. Reject wrong kinds, unknown versions and
   keys, missing nullable fields, invalid tags, conflicting branches and
   unsupported enums. Apply explicit range, calendar and semantic checks
   independently of optional validator format assertions.
3. Compare decoded fields to typed results. Include integers around 2^53
   and the uint64 maximum, subnormal and extreme finite binary64 values,
   negative zero, nonfinite injection, missing versus zero, resets,
   incomplete sessions, schema mixtures, reordered manifests, hostile
   Unicode, invalid byte paths, warnings and zero retained rows.
   Verify that the optional trend projection agrees with ordinary trends.
4. Compare text against signed v0.13.0 at identical paths. Freeze the help
   and usage deltas explicitly. Exercise empty argv, malformed tails,
   option-like filenames and unsupported commands. Verify zero scans and
   zero input opens on usage errors, one execution on success, empty
   stdout on late replay failure and correct handling of full devices,
   closed pipes, short writes and deferred flush failures.
5. Measure bytes, elapsed time, scratch and RSS separately. Use bounded
   fixtures for full schema validation and streaming or counting checks
   for worst-case expansion. Keep the existing unfiltered quality gates.

### Alternatives and consequences

A single extensible object would make accidental additions hard to detect.
Closed per-kind documents make evolution explicit at the cost of more
fixtures. ASCII escaping expands some paths but gives a simple length
bound and keeps controls off the terminal. Universal decimal strings
would burden consumers of small indices. A field-specific rule keeps
large exact values portable. A full DOM simplifies serialization but
duplicates large results. Two traversals add CPU work to protect the
pre-output failure boundary. A separate validator adds a CI dependency
and checks assumptions the producer could otherwise share with its tests.

### Next decisions

Approve payload contracts sequentially, starting with `evidence_forecast`.
For each, specify all keys in order, ranges, states, maximum lengths,
examples, fixtures and the encoded byte proof. Approve the manifest
provenance service contract before implementing either affected service
consumer. Keep changes to API boundaries, new dependencies, implementation
and publication subject to the owner's separate approvals.

## ADR-095: Specify version 1 of the evidence forecast JSON report

- **Status:** Approved
- **Baseline:** `e1d76e2f1839486c80c72baf36c2371ebbe8227e`, following ADR-094.
- **Scope:** Specify the first command-specific payload for the 0.14.0
  target. This decision covers documentation only. Schema installation,
  production code, test fixtures and a version change require later work.

### Decision

Apply ADR-093 and ADR-094 to `memoptima forecast evidence <FILE> --format json`.
Use `report_kind` equal to `evidence_forecast` and `report_version` equal
to the integer token `1`. Keep `memoptima forecast evidence <FILE>` on the
existing text path. Keep help, usage, output errors and SIGPIPE behavior
within ADR-094. Exclude manifest evaluation and live assessment.

Run `forecast::forecast_evidence_artifact` once. Render the completed
`EvidenceForecastSummary` through a private CLI adapter. Do not retain
the samples, refit the model, infer a status from a diagnostic or reopen
the file. Reuse the public service without new public declarations or
changes to the input grammar, evidence schemas or forecast mathematics.

### Report semantics

This report estimates the time from the latest observation to a stable
finite `memory.max` using `memory.current`. It includes potentially
reclaimable file cache. A crossing estimate cannot establish that an OOM
event will occur or that a leak exists. Retain the existing text caveat
and publish this interpretation with the schema. Do not add a diagnostic
classification, confidence score or recommendation.

The report version, reporting executable version and evidence producer
version are distinct. Use `memoptima::version()` verbatim for the envelope.
For this version require 1 to 64 ASCII characters forming three or four
dot-separated nonnegative decimal components. The project version must
satisfy this at build/test time. No tag prefix or program name.

The service returns neither producer version nor input schema. Omit both.
The ADR-094 manifest provenance array applies to manifest analyses only.
This command takes one file. Use `inspect evidence` for source metadata,
bearing in mind that a later inspection may observe a changed file.

### Closed field contract

Emit the ADR-094 envelope in order, then the following members of `data`
in table order. Require every member, including nullable ones.

| Member | Source | Meaning |
|---|---|---|
| `artifact_path` | `summary.artifact_path.native()` | The supplied Linux pathname bytes in the ADR-094 tagged object, with `encoding` before `value`. |
| `incomplete` | `summary.incomplete` | True when the accepted traversal lacked a terminal record. |
| `sample_count` | `summary.sample_count` | Number of consumed sample records, including samples without containers. Unsigned 32-bit JSON integer. |
| `containers` | `summary.containers` | Ordered array. Empty is valid. |

Preserve the exact argument, including relative spelling, repeated separators
and trailing spaces. No expansion, resolution or normalization. The path
must contain 1 through 4,095 bytes without NUL. Use `utf8` for valid UTF-8
and `hex` for the entire byte sequence otherwise. Validate these conditions
on the original bytes. Document that absolute paths and full container IDs
may be sensitive. The CLI passes the path directly to Linux `open`.
Revisit the bound if the opening strategy or supported platform changes.

Each container object has exactly five members in this order.

| Member | Source and representation |
|---|---|
| `container_id` | Full canonical 64-character lowercase hexadecimal Docker ID. |
| `observed_sample_count` | Unsigned JSON integer from 1 through `sample_count`. |
| `status` | Explicit stable token from the status table. |
| `growth_bytes_per_second` | Positive finite binary64 as an ADR-094 JSON number when available, otherwise null. |
| `estimated_time_to_memory_max_ms` | Exact millisecond count from `estimated_time_to_memory_max->count()` as a canonical decimal string when available, otherwise null. |

Duration ranges from `"0"` through `"9223372036854775807"` on the
supported signed 64-bit millisecond representation. Freeze this range
independently of ABI. Require a compatibility decision before shipping
a producer capable of returning wider durations. An estimate below one
millisecond can floor to zero. Do not round it up or substitute null.
Do not derive duration from a formatted slope. Rates such as `20` are
JSON numbers even when their spelling has no decimal point.

Use the existing map-derived ID order. Validate strict ascending order
with a previous-ID view, without sorting or allocating another collection.
One ID can occur across paths. No path, session or epoch is part of a row
key. Equal current and maximum projections for one canonical ID within
a sample count once. Conflicting projections reject the entire artifact
under ADR-072 and ADR-081. Preserve the existing line-numbered diagnostic.

### Status mapping and invariants

The tokens below exactly match the current `EvidenceForecastStatus` names.
Map each enumerator explicitly. Never serialize its ordinal or rely on
automatic reflection. The wire names remain fixed if C++ names change.
The last column describes existing behavior without redefining the model.

| Token | Numeric fields | Interpretation |
|---|---|---|
| `available` | Both present | The service returned a crossing estimate. |
| `not_applicable_unlimited_memory_max` | Both null | The projected maximum is unlimited. |
| `unavailable_container_not_observed_continuously` | Both null | The ID was missing from at least one sample. |
| `unavailable_current_memory` | Both null | A required current reading was missing. |
| `unavailable_memory_max` | Both null | A required maximum was unavailable. |
| `unavailable_invalid_timestamp` | Both null | Reserved mapping for the public enumerator. See below. |
| `unavailable_insufficient_observations` | Both null | Too few observations for a fit. |
| `unavailable_insufficient_observation_window` | Both null | The observed interval was too short. |
| `unavailable_non_increasing_timestamps` | Both null | Valid capture times did not increase strictly. |
| `unavailable_unstable_memory_max` | Both null | The finite maximum changed. |
| `unavailable_already_at_or_above_memory_max` | Both null | The last current reading reached or exceeded the maximum. |
| `unavailable_non_positive_growth` | Both null | Fitted growth did not support a future crossing. |
| `unavailable_time_to_limit_out_of_range` | Both null | The duration was outside the supported range. |
| `unavailable_numeric_result` | Both null | The service could not provide a usable numerical result. |

ADR-093 describes two optional members. They are separate C++ optionals
but the evidence service populates them together. In particular, a lower
level `MemoryLimitForecast` can retain growth when no duration is available.
The evidence service discards that growth. Never recover it in the writer.
Reject an inconsistent typed result before emitting any bytes.

Apply the following cross-field checks in addition to the schema.

- Zero samples imply zero rows. Positive sample counts may also have no rows.
  Every row's observation count must be at most the report sample count.
- An observation count below the sample count is equivalent to the
  discontinuity status. Every other status requires equal counts.
  The service applies discontinuity after traversal, overriding earlier
  per-ID failures. A later valid reading cannot clear a latched source
  failure. Missing current is tested before maximum on the same observation.
- With the current service, an available row requires at least three
  observations. The writer does not reconstruct the ten-second window
  or re-evaluate eligibility. An incomplete report may have available rows.
  A validated terminal record closes a report even if sampling ended
  early. Do not reinterpret `incomplete` as the terminal outcome.
- The current service never assigns `unavailable_invalid_timestamp`.
  Invalid timestamp syntax fails artifact validation. Keep the enum
  mapping for typed-result tests only. Never convert a traversal error
  into a successful report. Test rare numeric states through typed inputs
  where no reproducible artifact exists.

### Schema specification

The following document specifies the future
`docs/schemas/reports/evidence_forecast/v1.schema.json`. It is not an
installed schema in this decision. ADR-094 lexical checks and the semantic
checks above remain mandatory even when a schema validator accepts a value.

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "type": "object",
  "additionalProperties": false,
  "required": ["report_kind", "report_version", "application_version", "data"],
  "properties": {
    "report_kind": {"const": "evidence_forecast"},
    "report_version": {"type": "integer", "const": 1},
    "application_version": {
      "type": "string", "maxLength": 64,
      "pattern": "^[0-9]+(?:\\.[0-9]+){2,3}(?![\\s\\S])"
    },
    "data": {"$ref": "#/$defs/data"}
  },
  "$defs": {
    "path": {
      "oneOf": [
        {
          "type": "object", "additionalProperties": false,
          "required": ["encoding", "value"],
          "properties": {
            "encoding": {"const": "utf8"},
            "value": {
              "type": "string", "minLength": 1, "maxLength": 4095,
              "not": {"pattern": "\\u0000"}
            }
          }
        },
        {
          "type": "object", "additionalProperties": false,
          "required": ["encoding", "value"],
          "properties": {
            "encoding": {"const": "hex"},
            "value": {
              "type": "string", "minLength": 2, "maxLength": 8190,
              "pattern": "^(?:(?!00)[0-9a-f]{2}){1,4095}(?![\\s\\S])"
            }
          }
        }
      ]
    },
    "data": {
      "type": "object", "additionalProperties": false,
      "required": ["artifact_path", "incomplete", "sample_count", "containers"],
      "properties": {
        "artifact_path": {"$ref": "#/$defs/path"},
        "incomplete": {"type": "boolean"},
        "sample_count": {"type": "integer", "minimum": 0, "maximum": 4294967295},
        "containers": {
          "type": "array", "maxItems": 2840586, "items": {"$ref": "#/$defs/row"}
        }
      },
      "if": {"properties": {"sample_count": {"const": 0}}},
      "then": {"properties": {"containers": {"maxItems": 0}}}
    },
    "row": {
      "type": "object", "additionalProperties": false,
      "required": [
        "container_id", "observed_sample_count", "status",
        "growth_bytes_per_second", "estimated_time_to_memory_max_ms"
      ],
      "properties": {
        "container_id": {
          "type": "string", "minLength": 64, "maxLength": 64,
          "pattern": "^[0-9a-f]{64}$"
        },
        "observed_sample_count": {"type": "integer", "minimum": 1, "maximum": 4294967295},
        "status": {
          "enum": [
            "available",
            "not_applicable_unlimited_memory_max",
            "unavailable_container_not_observed_continuously",
            "unavailable_current_memory",
            "unavailable_memory_max",
            "unavailable_invalid_timestamp",
            "unavailable_insufficient_observations",
            "unavailable_insufficient_observation_window",
            "unavailable_non_increasing_timestamps",
            "unavailable_unstable_memory_max",
            "unavailable_already_at_or_above_memory_max",
            "unavailable_non_positive_growth",
            "unavailable_time_to_limit_out_of_range",
            "unavailable_numeric_result"
          ]
        },
        "growth_bytes_per_second": {"type": ["number", "null"]},
        "estimated_time_to_memory_max_ms": {"type": ["string", "null"]}
      },
      "if": {"properties": {"status": {"const": "available"}}},
      "then": {
        "properties": {
          "observed_sample_count": {"minimum": 3},
          "growth_bytes_per_second": {"type": "number", "exclusiveMinimum": 0},
          "estimated_time_to_memory_max_ms": {
            "type": "string", "maxLength": 19,
            "pattern": "^(?:0|[1-9][0-9]{0,18})(?![\\s\\S])"
          }
        }
      },
      "else": {
        "properties": {
          "growth_bytes_per_second": {"type": "null"},
          "estimated_time_to_memory_max_ms": {"type": "null"}
        }
      }
    }
  }
}
```

After decoding, validate the UTF-8 byte limit, canonical choice of path
tag, scalar validity, field order for producer fixtures, exact token types,
binary64 finiteness and signed duration maximum separately. JSON Schema
integer validation alone can accept `1.0`. A 19-digit duration can exceed
the operational limit. Neither case is valid on the wire.

### Worked fixtures

These examples use an illustrative reporting version of 0.14.0.
Each line is a separate document ending in one LF. Run the existing
`forecast_v1.jsonl` and `forecast_v2.jsonl` fixtures at the same path
`f` in turn. Both project the same eligible series.

```json
{"report_kind":"evidence_forecast","report_version":1,"application_version":"0.14.0","data":{"artifact_path":{"encoding":"utf8","value":"f"},"incomplete":false,"sample_count":3,"containers":[{"container_id":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","observed_sample_count":3,"status":"available","growth_bytes_per_second":20,"estimated_time_to_memory_max_ms":"5000"}]}}
```

Remove the middle observation of the ID while keeping the sample record.
The record count remains three.

```json
{"report_kind":"evidence_forecast","report_version":1,"application_version":"0.14.0","data":{"artifact_path":{"encoding":"utf8","value":"f"},"incomplete":false,"sample_count":3,"containers":[{"container_id":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","observed_sample_count":2,"status":"unavailable_container_not_observed_continuously","growth_bytes_per_second":null,"estimated_time_to_memory_max_ms":null}]}}
```

Retain only the valid start record at the path consisting of byte FF.

```json
{"report_kind":"evidence_forecast","report_version":1,"application_version":"0.14.0","data":{"artifact_path":{"encoding":"hex","value":"ff"},"incomplete":true,"sample_count":0,"containers":[]}}
```

### Encoded byte proof

The following bounds apply to results of the CLI service under current
reader limits. They do not impose new artifact acceptance rules.

1. The input reader admits at most 536,870,912 physical bytes. Each distinct
   ID requires at least one separate container object. For either evidence
   version, retain only the object punctuation, required ID and path,
   memory object and six required fields below. Replace scalar values
   with one byte, the path with an empty string and groups with empty
   objects. This 189-byte lower-bound witness is deliberately **not**
   a valid observation.

```text
{"container_id":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","cgroup_path":"","memory":{"current_bytes":0,"high_bytes":0,"max_bytes":0,"events":{},"stat":{},"psi":{}}}
```

   The parser requires these ASCII keys and a 64-digit hexadecimal ID.
   Escaped spellings cannot shorten them. No two observations share
   physical bytes. Ignoring every other byte gives at most
   `floor(536870912 / 189) = 2840586` rows. The inspection limit of
   4,096 identities and the per-sample writer limit do not bound this map.
2. With the specified compact spelling, a 64-byte version, empty UTF-8
   path value, `false`, ten-digit sample count, empty array and final LF
   take 261 bytes. This counts both array brackets. Add at most
   `4095 * 6 = 24570` path bytes. A hex path needs fewer bytes and a
   shorter tag. The fixed allowance is 24,831 bytes.
3. An available row with a 64-byte ID, ten-digit count, `available`,
   a one-byte rate and a quoted 19-digit duration occupies 223 bytes.
   Allow 32 bytes for the positive general-format rate. Binary64 needs
   at most 17 significant digits for round trip. Scientific notation
   adds a point, exponent marker, sign and at most three exponent digits.
   General fixed notation near zero also fits the allowance. This gives
   at most 254 bytes. The longest other token is the 47-byte
   `unavailable_container_not_observed_continuously`. With two nulls
   that row occupies 247 bytes. Allow 256 bytes per row including one
   separator and one spare byte.
4. Set the inclusive version-1 encoded limit to
   `24831 + 2840586 * 256 = 727214847` bytes, including LF.
   This is a conservative ceiling, not a target allocation or a claim
   that any input can attain it. Reopen this proof before supporting an
   input schema that invalidates the lower bound. Keep checked 64-bit
   accounting even though this ceiling fits in 32 bits.

### Workspace and output failure

Traverse the existing result vector twice under ADR-094. The first pass
checks every invariant and accounts for the complete encoded length.
Use a constant-size row view and compare IDs to the preceding row.
Stream the tagged path directly without materializing its escaped form.
The second pass uses the same encoders over the immutable result.
No extra row collection, output-sized string or per-row allocation.

The maximum writer-owned workspace is 80 KiB within the ADR-094
256 KiB allowance. Charge 64 KiB for the output chunk and at most
16 KiB combined for scalar conversion, validation, counters, sink
state and stack temporaries. Use fixed token views and reuse conversion
space. This is a design budget. Before merging a writer require measured
stack and heap evidence, no per-row allocation growth and separate RSS
measurements covering the pre-existing service map and result vector.
The byte proof alone cannot establish peak process memory.

Use ADR-094 diagnostics and exit behavior. Malformed input, conflicting
duplicates, invalid typed results and limit failures before emission
produce no stdout. Empty and ineligible reports succeed. Detect final
flush failures even though the current text forecast path lacks an
explicit flush check. Preserve the existing text path. On an output
failure the caller must discard any prefix.

### Acceptance matrix for a later implementation

- Check the three complete examples, all 14 typed mappings, v1/v2
  projection parity, optional v2 source failures and hand-authored
  required metrics marked not exposed. Check present zero, missing,
  unlimited, invalid time syntax and equal valid timestamps separately.
- At 0, 5 and 10 seconds use 0, 10000 and 20000 bytes against 20001.
  Expect 2000 B/s and `"0"` ms. Check the duration strings
  `"9007199254740991"`, `"9007199254740992"` and the signed maximum
  through typed results. Reject `"9223372036854775808"`, `"01"`,
  `"-1"`, a bare number and a nonfinite or nonpositive available rate.
- Reject any missing or extra member, duplicate key, unknown status,
  uppercase ID, duplicate or unsorted row, discontinuity/count mismatch,
  inconsistent null pair, zero observations on a row, hex for valid
  UTF-8, odd hex, embedded path NUL and overlong decoded path.
  Distinguish invalid wire fixtures from invalid artifact inputs.
- Include start-only input, no containers, a complete series without
  a terminal record and a valid failed terminal record. Verify that
  changing paths does not split a canonical ID. Exercise 4,097 IDs
  across three samples and late failures. Do not silently drop IDs.
- Compare default stdout, stderr and status with signed v0.13.0 under
  ADR-094. Exercise option-like paths, invalid suffixes, both pipe
  dispositions, full devices, immediate and deferred output errors.
  Validate installed schema bytes and golden documents offline.
- Use arithmetic boundary tests for the ceiling and one-byte excess.
  Use reduced test limits for end-to-end overflow checks. Measure the
  largest feasible valid inputs separately from synthetic sink tests.
  Do not claim a maximum-size production run from the arithmetic proof.

### Alternatives and consequences

A numeric duration would lose exactness in common consumers. A decimal
string keeps milliseconds exact. Reconstructing growth from the lower
layer would change the public meaning of unavailable rows. Encoding only
available rows would conceal missing observations and unlimited limits.
Adding schema metadata would require extending the current service.
Keeping the existing source restricts provenance but avoids a second
read and preserves ADR-081 equivalence.

The first payload can exercise the shared writer without waiting for
the manifest provenance extension. This decision freezes the v1 contract
for implementation planning. Shipping the schema, implementing the
writer and changing the application version require separate approval.

## ADR-096: Specify version 1 of the evidence inspection JSON report

- **Status:** Approved
- **Baseline:** `9d0b29eea8f1c4cd9a8afca4f86960ddc3fa4cb7` after PR #127.
- **Scope:** Documentation only. No CLI, schema installation, service,
  public API, input grammar, release or implementation change.

### Decision

Apply ADR-093 and ADR-094 to `memoptima inspect evidence <FILE> --format json`.
Only the exact trailing pair selects JSON. Match the complete invocation
before opening the file. Preserve option-like file names. Keep the existing
text report by default. Update only the inspect usage and help entries per
ADR-094, retaining the existing shared option description and forecast form.

Call `inspect_evidence_artifact` exactly once. Use its completed immutable
`EvidenceInspectionSummary`. Never replay, infer omitted records or scrape
terminal output. The ordered envelope is `report_kind` = `evidence_inspection`,
`report_version` = integer 1, `application_version` from the reporting CLI
(same version grammar as ADR-095), then `data`. Use the same report version
for both input schemas. Do not copy the forecast's ID-only grouping.

### Closed field contract

Every object is closed. Every listed key is required in producer order.
U32 means a JSON integer token from 0 to 4294967295. U64 means a canonical
decimal string from `"0"` to `"18446744073709551615"`. No sign or leading
zero except zero itself. UTC means a calendar-valid `YYYY-MM-DDTHH:MM:SS.sssZ`.
Keep capture order, even when timestamps repeat or go backwards.

| Ordered data member | Source and constraints |
|---|---|
| `artifact_path` | Original Linux argument, ADR-094 encoding/value object as in ADR-095, 1–4095 bytes excluding NUL. |
| `artifact_schema_version` | `schema_version`, integer 1 or 2. |
| `producer_application_version` | Summary `application_version`, 1–64 printable ASCII bytes. Preserve arbitrary producer spelling. |
| `requested_sample_count` | Positive U32. |
| `requested_interval_ms` | U64. Preserve the normalized summary string, including zero. |
| `completed_sample_count` | U32, at most requested, including samples without containers. |
| `first_capture_at_utc`, `last_capture_at_utc` | UTC, both null exactly when no samples were consumed. Map empty service sentinels only in that case. |
| `discovery_warning_count`, `skipped_container_count` | U64 totals. No extrapolation to unobserved identities. |
| `incomplete` | Boolean, true exactly when the terminal record is absent. |
| `terminal_outcome` | Null for the empty sentinel when incomplete. Otherwise `completed`, `interrupted` or `failed`. Completed requires all requested samples. |
| `containers` | Array of 0–4096 identity rows. No samples implies no rows. |
| `schema_v2` | Null for v1. Required object for v2, even with no observations. |

A failed terminal record is a valid observation of session termination.
It is distinct from failure to inspect the artifact. Never synthesize
failure details, session start or end instants absent from the summary.

### Identity rows and interval support

In order, emit `container_id` (64 lowercase hexadecimal characters),
`cgroup_path` (Unicode string, 0–4096 UTF-8 bytes), `samples_seen` (positive
U32 at most completed), `first_seen_at_utc`, `last_seen_at_utc` (UTC),
`unavailable_samples` (U32 at most seen), `oom_kills`, `oom_events`,
`max_events`, `high_events` (counter objects), `complete_event_interval_count`
and `reset_observation_count` (U32). Single observations have equal endpoints.
Validate strict ascending pairs by full ID then unsigned original path bytes.
Keep multiple paths for one ID. Duplicate pairs within a sample fail inspection.

The artifact path is an OS byte sequence. The cgroup path is bounded JSON
text from the artifact. Preserve empty text, repeated separators, embedded
NUL as `\u0000`, controls and normalization form. Do not use the Linux
pathname encoder for this member. Treat both paths and IDs as sensitive.
Escape decoded strings again before terminal display.

Each counter has `lower_bound` then `compatible_interval_count` (U32).
Emit null for the bound exactly when count is zero. Otherwise emit U64,
including `"0"` for measured zero. Use the service's `has_interval_evidence()`.
No evidence means the underlying accumulator has no reportable value.

The counters map respectively to hierarchical `memory.events` keys
`oom_kill`, `oom`, `max` and `high`. Only consecutive samples of the same
identity with strictly increasing capture times and both readings support
a counter. A decrease contributes the later reading. Count a reset once
per affected interval even when multiple counters decreased. Complete
intervals support all four counters. Missing current alone increases
`unavailable_samples` without invalidating event support. Local counters,
PSI and swap do not enter this missing-sample count.

Validate each support and reset count against `samples_seen - 1`.
Complete count cannot exceed any support. Reset count cannot exceed
the sum of supports. Do not require resets to be limited to complete
intervals. Validate aggregate constraints without reconstructing individual
deltas, counter chronology or OOM causality.

### Schema-v2 coverage

Emit `invalid_container_id_entry_count`, `container_limit_omitted_entry_count`
(U64, checked sum equals `skipped_container_count`), then `signals`.
Emit exactly 37 objects, each with `metric` then U64 `observed`,
`not_exposed` and `unavailable`. The three counts per metric must sum
without overflow to the sum of all `samples_seen` values. This denominator
counts observations across identities. It excludes skipped entries.
Use the following fixed metric names in order with explicit mappings.
A later vocabulary expansion requires a report version decision.

```text
memory.current_bytes
memory.min_bytes
memory.low_bytes
memory.high_bytes
memory.max_bytes
memory.peak_bytes
memory.events.low
memory.events.high
memory.events.max
memory.events.oom
memory.events.oom_kill
memory.events.oom_group_kill
memory.events_local.low
memory.events_local.high
memory.events_local.max
memory.events_local.oom
memory.events_local.oom_kill
memory.events_local.oom_group_kill
memory.stat.anonymous_bytes
memory.stat.file_backed_bytes
memory.stat.inactive_file_bytes
memory.stat.active_file_bytes
memory.stat.shmem_bytes
memory.stat.file_dirty_bytes
memory.stat.file_writeback_bytes
memory.stat.workingset_refault_anon
memory.stat.workingset_refault_file
memory.stat.pgmajfault
memory.swap.current_bytes
memory.swap.high_bytes
memory.swap.max_bytes
memory.swap.peak_bytes
memory.swap.events.high
memory.swap.events.max
memory.swap.events.fail
memory.psi.some
memory.psi.full
```

### Encoded size and lifecycle

Use checked 64-bit accounting with an inclusive ceiling of 104899840
bytes including LF. Reserve 32768 bytes for the envelope, metadata,
array delimiters and v2 fields outside the rows. The longest encoded
artifact path uses at most 24570 content bytes plus its wrapper. Both
versions together need at most 256 content bytes. All remaining fixed
keys, syntax, totals and timestamps fit in 4096 bytes.

Allow 25600 bytes per identity including a separator. Escaped path content
costs at most 24576 bytes. The remaining 1024 cover the ID, two timestamps,
four counters (under 96 bytes each), integer counts, fixed keys and syntax.
Allow 256 bytes per coverage row including its separator, a metric under
64 ASCII bytes, three quoted decimals of at most 22 bytes each and keys.
Thus `32768 + 4096 * 25600 + 37 * 256 = 104899840`. Use this conservative
bound for validation only. Revisit it if any input domain changes.

Traverse twice with the private shared writer, preserving service order
and comparing only to the preceding identity. Require at most 80 KiB of
writer workspace including the 64 KiB chunk. Measure heap, stack and
service RSS separately. No sorted copy or per-row allocation.
Apply ADR-094 exit codes, diagnostics, final flush and SIGPIPE rules.
Usage, service and preflight errors leave stdout empty. Consumers discard
output on any failure, including a partial write.

### Verification and next gate

The Draft 2020-12 schema and examples follow below.
The eventual schema destination is
`docs/schemas/reports/evidence_inspection/v1.schema.json`. Verify token types,
field order, calendar dates, unsigned bounds, path byte lengths and all
cross-field invariants beyond schema validation.

- Compare start-only v1 and v2, empty samples, incomplete sessions and
  each terminal outcome. Check zero interval and distinct producer versions.
- Exercise a path of byte FF, embedded NUL in cgroup text, empty cgroup
  text, same ID across two layouts, duplicate identity and 4096 vs 4097 pairs.
- Distinguish unsupported, zero and positive bounds, gaps, non-increasing
  time, partial support, simultaneous resets, missing current and overflow.
- Check every signal in each state, empty coverage, missing or reordered
  metrics, inconsistent skip totals, invalid U64 tokens and late errors.
- Freeze unchanged default reports against the pre-change baseline.
  Verify usage before file access, one read per valid call, deterministic
  bytes, size boundaries, full devices, closed pipes and installed schema.

### Closed schema and examples

This decision specifies the schema without installing it. The semantic and
lexical checks above remain mandatory. Implementation and publication
require separate owner approval.

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "type": "object",
  "additionalProperties": false,
  "required": [
    "report_kind",
    "report_version",
    "application_version",
    "data"
  ],
  "properties": {
    "report_kind": {
      "const": "evidence_inspection"
    },
    "report_version": {
      "type": "integer",
      "const": 1
    },
    "application_version": {
      "type": "string",
      "maxLength": 64,
      "pattern": "^[0-9]+(?:\\.[0-9]+){2,3}(?![\\s\\S])"
    },
    "data": {
      "$ref": "#/$defs/data"
    }
  },
  "$defs": {
    "path": {
      "oneOf": [
        {
          "type": "object",
          "additionalProperties": false,
          "required": [
            "encoding",
            "value"
          ],
          "properties": {
            "encoding": {
              "const": "utf8"
            },
            "value": {
              "type": "string",
              "minLength": 1,
              "maxLength": 4095,
              "not": {
                "pattern": "\\u0000"
              }
            }
          }
        },
        {
          "type": "object",
          "additionalProperties": false,
          "required": [
            "encoding",
            "value"
          ],
          "properties": {
            "encoding": {
              "const": "hex"
            },
            "value": {
              "type": "string",
              "minLength": 2,
              "maxLength": 8190,
              "pattern": "^(?:(?!00)[0-9a-f]{2}){1,4095}(?![\\s\\S])"
            }
          }
        }
      ]
    },
    "decimal": {
      "type": "string",
      "maxLength": 20,
      "pattern": "^(?:0|[1-9][0-9]{0,19})(?![\\s\\S])"
    },
    "utc": {
      "type": "string",
      "minLength": 24,
      "maxLength": 24,
      "pattern": "^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}\\.[0-9]{3}Z$"
    },
    "data": {
      "type": "object",
      "additionalProperties": false,
      "required": [
        "artifact_path",
        "artifact_schema_version",
        "producer_application_version",
        "requested_sample_count",
        "requested_interval_ms",
        "completed_sample_count",
        "first_capture_at_utc",
        "last_capture_at_utc",
        "discovery_warning_count",
        "skipped_container_count",
        "incomplete",
        "terminal_outcome",
        "containers",
        "schema_v2"
      ],
      "properties": {
        "artifact_path": {
          "$ref": "#/$defs/path"
        },
        "artifact_schema_version": {
          "type": "integer",
          "enum": [
            1,
            2
          ]
        },
        "producer_application_version": {
          "type": "string",
          "minLength": 1,
          "maxLength": 64,
          "pattern": "^[ -~]+(?![\\s\\S])"
        },
        "requested_sample_count": {
          "type": "integer",
          "minimum": 1,
          "maximum": 4294967295
        },
        "requested_interval_ms": {
          "$ref": "#/$defs/decimal"
        },
        "completed_sample_count": {
          "type": "integer",
          "minimum": 0,
          "maximum": 4294967295
        },
        "first_capture_at_utc": {
          "anyOf": [
            {
              "$ref": "#/$defs/utc"
            },
            {
              "type": "null"
            }
          ]
        },
        "last_capture_at_utc": {
          "anyOf": [
            {
              "$ref": "#/$defs/utc"
            },
            {
              "type": "null"
            }
          ]
        },
        "discovery_warning_count": {
          "$ref": "#/$defs/decimal"
        },
        "skipped_container_count": {
          "$ref": "#/$defs/decimal"
        },
        "incomplete": {
          "type": "boolean"
        },
        "terminal_outcome": {
          "anyOf": [
            {
              "enum": [
                "completed",
                "interrupted",
                "failed"
              ]
            },
            {
              "type": "null"
            }
          ]
        },
        "containers": {
          "type": "array",
          "maxItems": 4096,
          "items": {
            "$ref": "#/$defs/row"
          }
        },
        "schema_v2": {
          "anyOf": [
            {
              "$ref": "#/$defs/v2"
            },
            {
              "type": "null"
            }
          ]
        }
      },
      "allOf": [
        {
          "if": {
            "properties": {
              "artifact_schema_version": {
                "const": 1
              }
            }
          },
          "then": {
            "properties": {
              "schema_v2": {
                "type": "null"
              }
            }
          },
          "else": {
            "properties": {
              "schema_v2": {
                "$ref": "#/$defs/v2"
              }
            }
          }
        },
        {
          "if": {
            "properties": {
              "incomplete": {
                "const": true
              }
            }
          },
          "then": {
            "properties": {
              "terminal_outcome": {
                "type": "null"
              }
            }
          },
          "else": {
            "properties": {
              "terminal_outcome": {
                "enum": [
                  "completed",
                  "interrupted",
                  "failed"
                ]
              }
            }
          }
        },
        {
          "if": {
            "properties": {
              "completed_sample_count": {
                "const": 0
              }
            }
          },
          "then": {
            "properties": {
              "first_capture_at_utc": {
                "type": "null"
              },
              "last_capture_at_utc": {
                "type": "null"
              },
              "containers": {
                "maxItems": 0
              }
            }
          },
          "else": {
            "properties": {
              "first_capture_at_utc": {
                "$ref": "#/$defs/utc"
              },
              "last_capture_at_utc": {
                "$ref": "#/$defs/utc"
              }
            }
          }
        }
      ]
    },
    "row": {
      "type": "object",
      "additionalProperties": false,
      "required": [
        "container_id",
        "cgroup_path",
        "samples_seen",
        "first_seen_at_utc",
        "last_seen_at_utc",
        "unavailable_samples",
        "oom_kills",
        "oom_events",
        "max_events",
        "high_events",
        "complete_event_interval_count",
        "reset_observation_count"
      ],
      "properties": {
        "container_id": {
          "type": "string",
          "minLength": 64,
          "maxLength": 64,
          "pattern": "^[0-9a-f]{64}$"
        },
        "cgroup_path": {
          "type": "string",
          "maxLength": 4096
        },
        "samples_seen": {
          "type": "integer",
          "minimum": 1,
          "maximum": 4294967295
        },
        "first_seen_at_utc": {
          "$ref": "#/$defs/utc"
        },
        "last_seen_at_utc": {
          "$ref": "#/$defs/utc"
        },
        "unavailable_samples": {
          "type": "integer",
          "minimum": 0,
          "maximum": 4294967295
        },
        "oom_kills": {
          "$ref": "#/$defs/counter"
        },
        "oom_events": {
          "$ref": "#/$defs/counter"
        },
        "max_events": {
          "$ref": "#/$defs/counter"
        },
        "high_events": {
          "$ref": "#/$defs/counter"
        },
        "complete_event_interval_count": {
          "type": "integer",
          "minimum": 0,
          "maximum": 4294967295
        },
        "reset_observation_count": {
          "type": "integer",
          "minimum": 0,
          "maximum": 4294967295
        }
      }
    },
    "counter": {
      "type": "object",
      "additionalProperties": false,
      "required": [
        "lower_bound",
        "compatible_interval_count"
      ],
      "properties": {
        "lower_bound": {
          "anyOf": [
            {
              "$ref": "#/$defs/decimal"
            },
            {
              "type": "null"
            }
          ]
        },
        "compatible_interval_count": {
          "type": "integer",
          "minimum": 0,
          "maximum": 4294967295
        }
      },
      "if": {
        "properties": {
          "compatible_interval_count": {
            "const": 0
          }
        }
      },
      "then": {
        "properties": {
          "lower_bound": {
            "type": "null"
          }
        }
      },
      "else": {
        "properties": {
          "lower_bound": {
            "$ref": "#/$defs/decimal"
          }
        }
      }
    },
    "v2": {
      "type": "object",
      "additionalProperties": false,
      "required": [
        "invalid_container_id_entry_count",
        "container_limit_omitted_entry_count",
        "signals"
      ],
      "properties": {
        "invalid_container_id_entry_count": {
          "$ref": "#/$defs/decimal"
        },
        "container_limit_omitted_entry_count": {
          "$ref": "#/$defs/decimal"
        },
        "signals": {
          "type": "array",
          "items": {
            "$ref": "#/$defs/signal"
          },
          "minItems": 37,
          "maxItems": 37
        }
      }
    },
    "signal": {
      "type": "object",
      "additionalProperties": false,
      "required": [
        "metric",
        "observed",
        "not_exposed",
        "unavailable"
      ],
      "properties": {
        "metric": {
          "enum": [
            "memory.current_bytes",
            "memory.min_bytes",
            "memory.low_bytes",
            "memory.high_bytes",
            "memory.max_bytes",
            "memory.peak_bytes",
            "memory.events.low",
            "memory.events.high",
            "memory.events.max",
            "memory.events.oom",
            "memory.events.oom_kill",
            "memory.events.oom_group_kill",
            "memory.events_local.low",
            "memory.events_local.high",
            "memory.events_local.max",
            "memory.events_local.oom",
            "memory.events_local.oom_kill",
            "memory.events_local.oom_group_kill",
            "memory.stat.anonymous_bytes",
            "memory.stat.file_backed_bytes",
            "memory.stat.inactive_file_bytes",
            "memory.stat.active_file_bytes",
            "memory.stat.shmem_bytes",
            "memory.stat.file_dirty_bytes",
            "memory.stat.file_writeback_bytes",
            "memory.stat.workingset_refault_anon",
            "memory.stat.workingset_refault_file",
            "memory.stat.pgmajfault",
            "memory.swap.current_bytes",
            "memory.swap.high_bytes",
            "memory.swap.max_bytes",
            "memory.swap.peak_bytes",
            "memory.swap.events.high",
            "memory.swap.events.max",
            "memory.swap.events.fail",
            "memory.psi.some",
            "memory.psi.full"
          ]
        },
        "observed": {
          "$ref": "#/$defs/decimal"
        },
        "not_exposed": {
          "$ref": "#/$defs/decimal"
        },
        "unavailable": {
          "$ref": "#/$defs/decimal"
        }
      }
    }
  }
}
```

Start record only from the v1 fixture at path `f`.

```json
{"report_kind":"evidence_inspection","report_version":1,"application_version":"0.13.0","data":{"artifact_path":{"encoding":"utf8","value":"f"},"artifact_schema_version":1,"producer_application_version":"0.12.0","requested_sample_count":3,"requested_interval_ms":"5000","completed_sample_count":0,"first_capture_at_utc":null,"last_capture_at_utc":null,"discovery_warning_count":"0","skipped_container_count":"0","incomplete":true,"terminal_outcome":null,"containers":[],"schema_v2":null}}
```

Start record only from the v2 fixture at the same path.

```json
{"report_kind":"evidence_inspection","report_version":1,"application_version":"0.13.0","data":{"artifact_path":{"encoding":"utf8","value":"f"},"artifact_schema_version":2,"producer_application_version":"0.12.0","requested_sample_count":3,"requested_interval_ms":"5000","completed_sample_count":0,"first_capture_at_utc":null,"last_capture_at_utc":null,"discovery_warning_count":"0","skipped_container_count":"0","incomplete":true,"terminal_outcome":null,"containers":[],"schema_v2":{"invalid_container_id_entry_count":"0","container_limit_omitted_entry_count":"0","signals":[{"metric":"memory.current_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.min_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.low_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.high_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.max_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.peak_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events.low","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events.high","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events.max","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events.oom","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events.oom_kill","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events.oom_group_kill","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events_local.low","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events_local.high","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events_local.max","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events_local.oom","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events_local.oom_kill","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.events_local.oom_group_kill","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.anonymous_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.file_backed_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.inactive_file_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.active_file_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.shmem_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.file_dirty_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.file_writeback_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.workingset_refault_anon","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.workingset_refault_file","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.stat.pgmajfault","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.current_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.high_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.max_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.peak_bytes","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.events.high","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.events.max","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.swap.events.fail","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.psi.some","observed":"0","not_exposed":"0","unavailable":"0"},{"metric":"memory.psi.full","observed":"0","not_exposed":"0","unavailable":"0"}]}}}
```

Full `forecast_v1.jsonl` at the same path, with measured zero increments.

```json
{"report_kind":"evidence_inspection","report_version":1,"application_version":"0.13.0","data":{"artifact_path":{"encoding":"utf8","value":"f"},"artifact_schema_version":1,"producer_application_version":"0.12.0","requested_sample_count":3,"requested_interval_ms":"5000","completed_sample_count":3,"first_capture_at_utc":"2026-01-01T00:00:00.000Z","last_capture_at_utc":"2026-01-01T00:00:10.000Z","discovery_warning_count":"0","skipped_container_count":"0","incomplete":false,"terminal_outcome":"completed","containers":[{"container_id":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","cgroup_path":"/docker/test","samples_seen":3,"first_seen_at_utc":"2026-01-01T00:00:00.000Z","last_seen_at_utc":"2026-01-01T00:00:10.000Z","unavailable_samples":0,"oom_kills":{"lower_bound":"0","compatible_interval_count":2},"oom_events":{"lower_bound":"0","compatible_interval_count":2},"max_events":{"lower_bound":"0","compatible_interval_count":2},"high_events":{"lower_bound":"0","compatible_interval_count":2},"complete_event_interval_count":2,"reset_observation_count":0}],"schema_v2":null}}
```

### Alternatives

An ID-only report would combine independent paths and misrepresent resets.
An all-zero v1 coverage object would suggest measurements the source never
provided. Reporting a numeric zero without support would conflate unknown
activity with a measured absence of increments.

## ADR-097: Preserve PSI counter deltas independently of capture-based stall estimates

- **Status:** Approved
- **Baseline:** v0.13.0 (`ce715f0`) and `main` after PR #129 (`b6ba14b`).
- **Target:** Next minor release, provisionally 0.14.0, under ADR-069.
- **Scope:** Documentation only. This decision specifies future behavior
  for the two pressure results in optional trend analysis and their
  presentation by `trends analyze <MANIFEST> --signals`. Implementation and
  release remain separate work. The v0.13.0 paired-presence rules still
  describe the current implementation.

### Context and evidence

ADR-056 retained cumulative PSI context for schema 1 because the sample clock
is read after collection. ADR-089 introduced an interval percentage for
schema 2. Schema 2 provides cumulative microseconds but still lacks per-read
timestamps. The sampling runner takes the UTC capture after the Docker scan
and mapping of the collected snapshots. The pressure pair therefore has
two sample timestamps and no measured duration between PSI reads.

Let R be the time of a PSI read and C the recorded capture time, expressed
on a common timeline for this example. With D = C - R, the capture interval
equals the read interval plus D2 - D1. Constant delay cancels. Changing scan
duration or position within the scan can bias the ratio in either direction.
Millisecond resolution and UTC clock adjustments introduce further uncertainty.
The artifact supplies no general bound on this error.

For a hypothetical 5,000,000 us read interval and 4,999,000 us of stalls,
the read-based share is 99.98%. A 4,998 ms capture interval would reject the
ratio. A 5,002 ms capture interval would yield about 99.94% and pass.
An in-range result alone cannot establish timing accuracy.

A local v0.13.0 CLI replay of complete synthetic schema-2 sessions with
5,000 ms between captures produced 100.00% for 5,000,000 us. For 5,000,001 us
both numbers disappeared with `invalid_interval`. This held independently for
some and full. The replay verifies the rejection boundary. It establishes
neither the cause of an excess in a real capture nor its production frequency.
No high-pressure host experiment is claimed.

### Decision

Retain the sample-based estimate to allow comparisons with earlier reports.
Preserve the exact unsigned difference of eligible cumulative totals even
when that estimate cannot be reported. An exact difference is arithmetic
on recorded counters. It does not prove continuity of a kernel object or
measure the time between reads. Never infer zero pressure from absence,
classify thrashing, diagnose an OOM, or trigger actions from these results.

This narrowly amends ADR-089's interpretation of stall share, ADR-090's
joint presence rule and ADR-091's paired N/A rule. ADR-056 remains in force
for schema 1. No other counter, gauge, epoch or forecast rule changes.

#### Pair selection and calculation

1. Apply ADR-090 independently to some and full. Use the last qualifying
   adjacent pair and its original support window. Preserve endpoint missing
   reasons, continuity breaks, required support and precedence. Never bridge
   a gap, substitute an older successful pair or combine some and full.
2. Require two observed totals, a nondecreasing counter and positive
   elapsed capture milliseconds. A decrease is `counter_reset` before
   testing duration. A non-increasing timestamp normally starts a new
   epoch. A defensive nonpositive duration within a pair has no usable
   interval. These cases yield neither number. Retain the existing window.
3. For an eligible pair compute D = newer total minus older total in
   uint64 microseconds. Preserve D, including zero, through all remaining
   checks. No change to the next pair's baseline or the counter history.
4. Check elapsed_ms against floor(UINT64_MAX / 1000) before forming
   E = elapsed_ms * 1000. Overflow yields `numeric_out_of_range`.
   Otherwise compare D and E as exact integers before any conversion.
   D > E yields `invalid_interval`, even for one microsecond of excess.
5. For D <= E retain the existing floating calculation of 100 * D / E
   without integer numerator multiplication. Require a finite result in
   [0, 100]. A representation failure yields `numeric_out_of_range`.
   Zero and exactly 100 are valid. Round only in the presentation layer.
   Do not use the requested period, schedule delay, rolling PSI averages
   or elapsed time of the full trend fit as a substitute denominator.

#### Public C++ result

Keep the existing `TrendPressureResult` fields, types and declaration order.
The single `status` describes the stall estimate. `stall_percent` is present
exactly for `available`. The presence of `delta_us` records successful
counter differencing on an eligible pair. No new enum or redundant stored
status is needed. The following table exhausts reachable result shapes.

| First applicable condition | status | delta_us | stall_percent |
|---|---|---|---|
| Missing endpoint | absent_in_v1, not_exposed or unavailable | absent | absent |
| Only one supported observation | insufficient_observations | absent | absent |
| Decreasing total | counter_reset | absent | absent |
| Nonpositive elapsed time on attempted pair | invalid_interval | absent | absent |
| Duration conversion overflow | numeric_out_of_range | D | absent |
| D exceeds representable E | invalid_interval | D | absent |
| Percentage representation failure | numeric_out_of_range | D | absent |
| Valid estimate | available | D | finite estimate |

An engaged percentage always implies an engaged delta. The converse no
longer holds. No percentage is synthesized for a missing counter.
No minimum gauge duration applies to a PSI pair. A decrease followed by an
equal reading can produce an available zero on the following pair.

#### Text and downstream contracts

Keep line names, field order, status spelling, support lines, precision and
rounding from ADR-091. Render each absent number independently as `N/A`.
For a five-second capture pair the following are illustrative outputs.

~~~text
psi_some delta_us=5000000 stall=100.00% status=available
psi_full delta_us=5000001 stall=N/A status=invalid_interval
psi_some delta_us=N/A stall=N/A status=counter_reset
~~~

These are independent examples. Render exact decimal microseconds even if
the displayed percentage rounds to 0.00%. Preserve default text without
`--signals`, exit codes, diagnostics and the session and trend tables.
Update the installed trend guide and public comments to identify `stall`
as an estimate over UTC captures. An excess alone cannot distinguish
timing skew, clock movement, counter discontinuity or inconsistent input.

A future trends JSON ADR must preserve independent nullability, exact
microseconds, estimate status and capture-time provenance under ADR-093/094.
It must consume typed results directly. This decision defines no JSON keys,
report version, command option or changes to inspection and forecast JSON.

### Compatibility and migration

The installed header currently promises joint presence. A caller that tests
only `delta_us` and dereferences `stall_percent` could access an empty
optional after this change. Check each optional before using its value.
Callers needing both may continue to require `status == available`.
Text consumers must accept an integer delta alongside `stall=N/A`.
Existing available estimates retain their previous numerical meaning and
formatting, including the risk of undetected timing bias.

ADR-069 treats both changes as public contract changes even with identical
C++ layout. Implementation requires a minor release,
migration notes, rebuilt clients and an audit of in-tree callers.
A 0.13.x documentation clarification may explain the old
limitations while retaining paired absence. No backport of changed behavior
is proposed. Existing artifacts require no conversion or resampling.

### Alternatives and limits

- Clamping to 100% or allowing a fixed tolerance fabricates a precision
  guarantee and can conceal inconsistent inputs. No error bound is recorded.
- Dropping all estimates avoids denominator bias but loses useful context
  for every historical session. Retention carries residual uncertainty
  even for available values. Document this wherever estimates are consumed.
- A separate delta status would duplicate the existing pair failure reason
  or optional presence for every reachable state. Revisit if future
  collection exposes independently qualified counter observations.
- Per-read monotonic timing could improve the denominator for new evidence.
  It requires a separate collection and artifact decision covering read
  boundaries, clock domain, precision, resets, lifecycle and compatibility.
  Existing samples cannot recover those timestamps.
- Restart identity, truncated JSONL recovery, new diagnostic classifications
  and automated control are separate decisions. A counter reset suppresses
  one pair and does not by itself establish a container restart.

### Verification required before release

1. Test both PSI lines independently with 5,000 ms and deltas 0, 1,
   4,999,000, 5,000,000, 5,000,001 and 5,001,000 us. Expect respectively
   0.00%, 0.00%, 99.98%, 100.00%, N/A and N/A with all six deltas intact.
   Include simultaneous in-range and excess results in both directions.
2. Hold D at 4,999,000 us and vary elapsed_ms across 4,998, 5,000 and
   5,002. Verify the rejection and the two distinct available estimates.
   Verify exact integer comparison near UINT64_MAX where conversion can
   conceal a one-microsecond excess. Exercise the last safe millisecond
   and the first overflowing one, including D = 0 on overflow.
3. Cover missing endpoints, schema 1, mixed sessions, session and epoch
   boundaries, identity gaps, sequence gaps, sparse gaps, one observation,
   reset, recovery, zero and negative elapsed time. Assert window and break
   provenance, precedence, no fallback and unchanged non-PSI counters.
4. Update joint-presence assumptions in public API tests, consumers and
   formatter tests. Exercise real CLI replay of complete synthetic artifacts
   with golden stdout, stderr and exit status. Compare default trends and
   unaffected signal lines byte for byte with the baseline.
5. Run the existing quality, sanitizer, Release memory-safety and installed
   client checks. Record any controlled live timing study separately from
   deterministic replay. Do not claim a measured accuracy improvement
   from preserving a delta.

## ADR-098: Distinguish observation continuity from container lifecycle continuity

- **Status:** Approved
- **Baseline:** `main` at `a15e8d5` after PR #131.
- **Scope:** Architecture and evidence requirements only. No implementation,
  new schema, command, status, public type or release change.

### Context

A Docker restart between two scheduled samples can preserve the canonical
container ID, exact cgroup path and memory maximum. The sampler can observe
both endpoints without observing the intervening absence. The previous
controlled Docker experiment recorded different directory inode numbers
(22696 and 22790) at the same path. Neither number is in the recorded
schema-2 samples. The external observation distinguished two cgroup
instances in that experiment. The offline analyzer cannot recover it.

A single process lifetime, a Docker execution and a cgroup instance are
different concepts. A process can restart inside an unchanged cgroup.
A cgroup can be recreated without evidence of the reason. No conclusion
about a Docker restart follows from a cgroup change alone.

### Reproducible example

Use a complete schema-2 session of eleven samples indexed i = 0 through
10, ten seconds apart. Keep one canonical ID, one path, a finite maximum
of 20,000 bytes and uninterrupted observations. Set memory.current to
10,000 + 100*i bytes for i < 5 and 100 + 100*(i - 5) thereafter. The
simulated lifecycle boundary immediately before i = 5 is external ground
truth. The same bytes could describe an application releasing memory.

Local replay using the PR #131 Release binary produced these results.

| Input | trends analyze | forecast evidence | forecast evaluate at 60 s |
|---|---|---|---|
| Stable ID and path | One continuous epoch, -131.82 B/s | 11 observations, non-positive growth | 3 origins, MAE 10.16 KiB |
| Same with both PSI totals reset at i = 5 | Same | Same | Same |
| Change only the path at i = 5 | Two series, each +10 B/s | Same ID-only group | No qualifying pairs |

The three valid origins by the current rules are at 20, 30 and 40 seconds.
Their respective holdouts at 80, 90 and 100 seconds all cross the boundary.
Each absolute error is 10,400 bytes. Neither segment spans one minute.
The control with two paths demonstrates the effect of separating histories.
It does not establish that a path change is a reliable restart detector.

### Decision

1. Preserve existing replay semantics for schema 1 and 2, including mixed
   catalogs. Treat continuity as continuity of observations under the
   command's existing rules. It provides no guarantee of a single runtime
   execution. State this limitation in the guides for all three commands
   before exposing the same interpretation in future trend and evaluation
   JSON reports. Historical artifacts require no migration.
2. Do not infer a boundary from a memory drop, rate reversal, counter
   decrease, unchanged path, elapsed time alone or a combination of those
   heuristics. Continue to apply existing gap and reset rules. A reset
   affects its eligible counter pair under ADR-090 and ADR-097. It cannot
   repair an unrelated gauge history. Never consult the current host to
   reconstruct an earlier instance during offline replay.
3. Require explicit evidence before introducing lifecycle-aware analysis.
   Model cgroup instance continuity separately from Docker execution
   continuity. Evidence can establish a boundary only within its specified
   identity domain. Missing, incomparable or ambiguous evidence means
   unknown. Two unknown observations do not establish a match.
4. Keep lifecycle-aware results separate from legacy semantics until a
   follow-up decision specifies collection, versioning, API and CLI
   behavior. A future result claiming verified continuity must never
   bridge a proven change or silently treat unknown evidence as verified.
   No version number or storage representation is reserved here.

### Command boundaries

- **Trends.** Preserve canonical ID and exact path grouping and all existing
  epoch termination rules. A future proven instance change must terminate
  the active history before accepting the next observation. Reset the OLS
  accumulator, limit estimate, optional gauge windows, matched-current
  windows and pairwise counters together. Preserve completed rows.
- **Single-artifact forecast.** ADR-072 and ADR-081 group by canonical ID
  alone. Keep equivalent duplicates counted once and reject conflicting
  same-sample memory observations as today. Merely changing trend identity
  cannot fix this consumer. For a future instance-aware report explicitly
  choose row cardinality, duplicate handling, support counts and status
  precedence before changing the ID-only contract or ADR-095 JSON.
- **Forecast evaluation.** Preserve ADR-083 eligibility and the existing
  session constraints. On a future proven boundary, isolate training
  history and pending origins before observing the new instance. No
  holdout or persistence comparison may cross it. Preserve valid earlier
  pairs under ADR-054. Do not discard an entire session or score missing
  holdouts as zero error.

### Evidence options and failure modes

A collector could retain an open cgroup directory handle across samples
and compare it with a freshly resolved directory in the same scope.
This is a candidate for bounded experiments. Comparing only a persisted
inode number risks reuse and collisions across hosts, mounts or boots.
An execution identifier from the runtime would answer a different
question and would add a dependency and access requirements. Neither
mechanism is approved here.

Before proposing a wire format, demonstrate stable provenance across the
reads in a sample, including replacement during collection. Test path
rebinding, deleted directories, permission failures and unavailable
identity sources. Specify resource limits for retained handles, cleanup,
privacy, token reuse and comparison across sessions. A session-scoped
token cannot establish cross-session continuity. Avoid raw host IDs and
a requirement for privileged Docker socket access in the default scanner.

### Verification and sequencing

- Preserve byte-for-byte legacy CLI results and current JSON reports for
  schema 1, schema 2 and mixed inputs. Include the three replay cases
  above and a same-instance legitimate memory release with identical
  observed values. Verify that neither gets a fabricated restart label.
- In an isolated live experiment record independent lifecycle ground
  truth. Compare uninterrupted use, restart between samples, visible
  absence, recreation at the same path, path change and restart of a
  process within a surviving cgroup. Include counter increases, equal
  totals and resets. Measure descriptor and collection costs.
- For future verified boundaries test both sides of the split, including
  insufficient support, zero eligible pairs, earlier completed pairs,
  missing identity between matching tokens and conflicting evidence.
- Review collection feasibility first. Require separate owner-approved
  contracts before implementing a new artifact version, public analysis
  interface or report. Apply ADR-069 to release classification.

### Consequences

The immediate decision prevents unsupported restart claims and preserves
historical reproducibility. Existing reports can still span an invisible
restart and show the wrong direction for the current execution. A user
with independent restart evidence can collect a fresh post-restart
session and analyze it alone. Splitting a manifest into several sessions
without isolating the input does not guarantee a fresh trend epoch.

## ADR-099: Define session-local evidence of cgroup directory identity

- **Status:** Approved
- **Baseline:** `main` at `3e81b9266212362e4129e0b7032ec933bc59c8ca` after PR #133.
- **Scope:** Collection semantics and feasibility criteria under ADR-098.
  No implementation, public type, module interface, evidence encoding,
  CLI behavior, release version or default setting is approved here.

### Problem and evidence

A Docker ID and path can survive directory replacement between samples.
Conversely, an application worker can restart while its cgroup survives.
The question for a collector is whether two adjacent observations refer to
the same cgroup directory at their respective endpoints. This is narrower
than uninterrupted execution, continuous path binding or process identity.

The [PR #133 experiment](https://github.com/Gojko-Reljic/MemOptima/blob/3e81b9266212362e4129e0b7032ec933bc59c8ca/docs/cgroup-instance-experiment.md) observed
different directory keys in all ten direct restarts and all ten stop/start
cycles. The keys matched in all twenty controls, including ten worker
replacements. The old descriptor's own key remained stable even when
relative reads failed with ENOENT. Comparing a cached key without a
retained descriptor also distinguished ten direct restarts on that host.
The experiment establishes neither universal uniqueness nor a performance
advantage. Its ordinary-filesystem A-B-A control demonstrates that equal
endpoint keys can conceal an intermediate path change.

### Existing boundaries

- In `src/linux/cgroup_v2/schema_v2_cgroup_memory_collector.cpp`,
  `OpenatCgroupMemoryV2SourceReader` already walks validated components
  and opens sources relative to one directory per collection. The final
  memory.current read helps finalize provisional availability under
  ADR-074 and ADR-076. It does not resolve the path again.
- The legacy reader in `cgroup_memory_reader.cpp` uses separate pathname
  reads. Do not assign retrospective identity evidence to either reader.
- `docker_container_scanner.cpp` discovers candidates and collects each
  one separately. `SamplingSessionDependenciesV2::scan_containers` returns
  a scan per invocation. Neither existing result provides an adjacent
  directory comparison. The sample UTC capture is not an identity token.

### Decision

Use a fresh directory anchor for each candidate and retain a bounded set
of previous anchors within one sampling session. Keep descriptors and
filesystem metadata inside the Linux collection layer. The session owns
the lifetime of this state. No global cache, Docker socket dependency or
privileged fallback is allowed. A future adapter must define how the
session commits or abandons a scan before implementation begins.

#### 1. Establish one observation

1. Select the canonical container ID and exact discovered path. Resolve
   from the trusted cgroup root using the existing component restrictions,
   directory checks, close-on-exec and no-follow behavior. Confirm the
   supported cgroup v2 mount and comparison scope. A retained descriptor
   from an earlier scan must never replace fresh path resolution.
2. Keep the newly opened directory alive while reading all sources for
   this observation, including the final current check. Preserve source
   limits, order and availability rules. Never fill a failed field from a
   second pathname lookup. Independently validate the memory observations.
3. Before accepting this candidate, resolve its path again from the
   validated root and compare the result with the read anchor while both
   are live. Recheck scope. A mismatch here invalidates this observation's
   provenance. It cannot establish a clean between-sample replacement.
   A failed recheck has the same conservative outcome. Do not admit
   these values into a verified history or retain them as a baseline.
4. A successful check establishes an endpoint for this candidate only.
   It does not make the files atomic or cover the remaining scan. A
   missing optional source does not by itself invalidate the directory.
   Conversely, a matched directory cannot supply a missing metric.

Keep the existing directory access mode as the reference for comparison.
PR #133 used O_PATH. Require permission-equivalence tests before substituting
it for O_RDONLY. Retain the actual read anchor, never a descriptor acquired
by reopening the path after the observation.

#### 2. Compare adjacent endpoints

Partition by session, validated mount/root scope, canonical ID and exact
path. Compare only consecutive sample sequences with one unambiguous
candidate per key. A change of mount, namespace or root invalidates
comparability even if the numeric keys agree. If scope cannot be verified,
return unknown. Never compare across hosts, sessions or a missing sample.

Within a proven common scope, compare the device and inode of the retained
and freshly validated anchors while both are open. Descriptor integers
are unsuitable identifiers. Equality is admissible only on supported
configurations where the implementation has established that a live
anchor prevents ambiguous key reuse. If that property is unverified,
equality remains unknown. Reject any inconsistent metadata. These labels
describe an internal decision table and reserve no serialized values.

| First applicable condition | Relation to previous sample | Next baseline |
|---|---|---|
| Invalid current provenance, ambiguous candidate or absent identity | Unknown | None |
| Valid current endpoint without a comparable predecessor | Unknown | Current if retained |
| Comparable endpoints with distinct directory keys | Changed | Current if retained |
| Comparable equal keys with established live-key guarantees | Matched | Current if retained |
| Comparison unavailable or inconclusive | Unknown | Current only if independently valid and retained |

A first observation has no predecessor. It can start a window. On change
or uncertainty, never extend the previous verified window. For valid A,
missing B and valid C, C cannot link back to A. If D matches C, that new
pair may qualify. If A is replaced by B between observations, B starts a
new window. If replacement occurs during B's reads and revalidation fails,
discard B as a baseline. No rule labels a Docker restart.

A non-observed candidate, a skipped entry, an aborted scan or an ambiguous
duplicate cannot silently preserve a predecessor for a later comparison.
Advance retained state only for successfully committed sample sequences.
On failure invalidate affected links, including all links if scope is lost.
Independent metric eligibility and existing epoch breaks still take priority
over any attempt to extend a series.

#### 3. Bound descriptor ownership

Use one retained anchor per admitted key and a bounded transient working
set. Let L be the finite soft descriptor limit, O a conservative count of
other occupied slots excluding retained anchors, T the peak transient
requirement including traversal, revalidation, files and output, and R
explicit headroom for other activity. The upper bound for retained anchors is

    min(4096, configured_cap, max(0, L - O - T - R))

Use checked, saturating arithmetic. A known unlimited limit still obeys
both caps. If a safe budget cannot be determined, retain nothing. The
formula is an admission ceiling, not a reservation. Recheck on pressure
and handle concurrent opens and limit reductions. Never raise host limits.

Remove absent entries before admission where discovery permits. Process
candidates in deterministic canonical ID and path order. Prefer existing
eligible keys, then fill free slots in that order. On shrink, retain only
the first eligible keys within the new cap. Replace one entry at a time
after comparison. Count any staged descriptors against the same budget.
Do not allocate two full generations. Logically pending entries cannot
be used until commit. On abort close staged entries and invalidate links.

If retention alone fails after a valid comparison, preserve that result
and leave the next predecessor absent. If opening or validating the current
anchor fails, issue no positive comparison. Distinguish resource pressure,
access denial and disappearance in future diagnostics. Release all owned
handles on eviction, interruption, failure and normal session exit.
Never sacrifice existing bounded collection to enlarge this cache.

### Replay and compatibility

Schema 1 and 2, including mixed catalogs, retain their current semantics.
Do not add fields, synthesize matches, reinterpret `continuous`, or consult
the replay host. No raw device, inode, mount ID, descriptor, host identity
or PID should enter portable evidence. Prefer an explicit adjacent relation
with its scope and reason over a persistent machine identifier. A separate
decision must specify encoding, validation and missing-evidence semantics.

For a future explicitly selected verified analysis, apply ADR-098 as follows.

- Trends must separate epoch history, gauge fits, matched current and
  counter pairs at a boundary. A match cannot override existing breaks.
- Single-artifact forecasts retain ADR-072 ID-only grouping today. Resolve
  row cardinality, same-sample duplicates and ADR-095 JSON compatibility
  before introducing instance-aware results. Do not silently select the
  newest segment or combine histories across a boundary.
- Evaluation must isolate training, persistence and pending holdouts.
  Keep earlier valid pairs under ADR-054. A holdout across a boundary
  cannot score an origin or count as a zero error.

### Rejected alternatives

A cached inode alone carries no live reference and cannot resolve reuse.
A retained handle alone can describe a detached directory indefinitely.
Counter resets and memory drops are ambiguous. A global cache adds lifetime
and scope hazards. Requiring a Docker API connection would change the
deployment model and answer a different identity question.

### Evidence required before implementation and release

Before selecting a production mechanism, establish live-key guarantees
and reliable scope checks on supported kernels, including mount rebinding,
namespace changes, inode reuse under churn and deletion with held handles.
Keep equality unknown where proof is missing. Test both supported Docker
layouts, directory traversal restrictions, permission changes and source
replacement during a read. Repeat the PR #133 controls on additional hosts.

Measure the complete C++ scan with final revalidation, representative
distinct cgroups, real descriptor limits and kernel memory accounting.
Specify configured_cap, T and R from those measurements. The experiment's
4,096 opens of one directory and Python timings cannot set those values.
Exercise zero capacity, eviction, EMFILE, ENFILE, cancellation, output
failure and repeated sessions. Verify cleanup and absence of stale links.

Require separate owner approval for module boundaries, portable evidence,
analysis and reporting contracts under ADR-069 and ADR-098. Include golden
legacy replay, A-gap-A, replacement during capture, valid pairs before
a boundary and post-boundary recovery. This decision alone cannot correct
historical forecasts or identify a restart hidden in existing artifacts.

## ADR-100: Defer production use of session-local cgroup identity evidence

- **Status:** Approved
- **Baseline:** `main` at `6bb05c7971aeabf163bb0f9b493bae98554f32e4` after PR #136.
- **Scope:** Assess ADR-099 readiness under ADR-098. This decision authorizes
  no implementation, interface, artifact, analysis, CLI or version change.

### Decision

Keep the retained-directory approach experimental. Preserve the ADR-099
decision table. No live configuration in the evidence below qualifies for
`Matched`. Defer production integration, including a change-only mode.
A change-only mode could identify some boundaries, but leaves every equal
pair unverified. Applying it to existing trends would either lose usable
pairs or silently treat uncertainty as continuity. A separate proposal
would need to explain that trade-off and define the consumer contract.

### What the experiments establish

| Evidence | Supported conclusion | Limit |
|---|---|---|
| [PR #133 controls](https://github.com/Gojko-Reljic/MemOptima/blob/3e81b9266212362e4129e0b7032ec933bc59c8ca/docs/cgroup-instance-experiment.md) | Keys differed across ten restarts and ten stop/start cycles. All twenty controls retained equal keys, including ten worker replacements. | A directory comparison cannot identify a worker or attribute a change to Docker. Cached keys also distinguished the tested restarts. |
| [PR #135 C++23 probe](https://github.com/Gojko-Reljic/MemOptima/blob/aca521abd455b494b9a46b2b4bb139de47b0eacb/experiments/cgroup-identity/README.md) | Five between-scan Docker restarts yielded Changed. Replacement before final resolution invalidated the candidate. A detached descriptor could not replace a fresh lookup. | Live coverage used systemd scopes. Controlled fixtures supplied the positive identity oracle. |
| [PR #136 boundaries](https://github.com/Gojko-Reljic/MemOptima/blob/6bb05c7971aeabf163bb0f9b493bae98554f32e4/experiments/cgroup-identity/BOUNDARIES.md) | Four series of 256 replacements showed no repeated key within a series. In 512 retained cases the old key stayed stable while relative opens failed. | Empty delegated leaves used two synthetic layouts. Repetition on one host cannot prove uniqueness across supported kernels. |
| PR #136 scope and recovery | Self-bind and separate namespace switches aborted the batch. Real EMFILE and injected ENFILE exercised recovery. | The namespace changes were real but the tree was a fixture. System-wide exhaustion was not induced. |

These observations are consistent with an endpoint comparison. They do
not establish continuous binding. In the controlled A-B-A case, the same
A was restored before revalidation. Matching A at both endpoints is
consistent with ADR-099 even though the path temporarily named B. This
differs from reuse of A's numeric key by a distinct object, which could
produce a false endpoint match. More churn can expose a counterexample
but cannot by itself justify a positive guarantee.

### How to interpret a comparison

Apply the following checks in order. The labels remain internal to the
experiment. The unit of comparison is one canonical ID and exact path in
one session and validated root, mount and namespace scope.

1. Loss of common scope invalidates all links in that scope. A new
   namespace with unchanged numeric keys cannot inherit the old history.
2. Reject a duplicate, absent candidate or failed final revalidation as a
   baseline. A mismatch during collection yields `Unknown`, never
   `Changed`. Earlier valid pairs remain valid. Independent metric
   availability still governs whether a value may be used.
3. Without an adjacent committed predecessor, return `Unknown`. An
   independently validated and retained current endpoint may seed a new
   window. A gap cannot be bridged by looking up an older key.
4. Distinct stable keys on comparable live anchors support `Changed`.
   The current endpoint may start a new window. Equal keys remain
   `Unknown` without positive evidence for the live-key guarantee.
   Reserve `Matched` for proven endpoint identity. Even a match cannot
   override existing epoch breaks or establish atomic metric reads.

For example, if B changes during collection, discard B. C starts fresh.
Only C-D could then form a verified pair, and only if a match can be
established. If B instead identifies a clean between-sample change, B-C
could qualify. Neither sequence proves a restart.

### Why the prototype cannot be promoted directly

In `experiments/cgroup-identity/probe.cpp`, `Session::scan` advances the
sequence before output is written. In `src/sampling/session_runner.cpp`,
collection precedes serialization completion, terminal record reservation
and `write_record`. A successful scan can still yield no accepted sample.
In particular, writing a failure terminal after a size-limit rejection
does not commit the rejected sample.

A future design must keep anchors pending until the session acknowledges
the corresponding sample. Count pending handles against the same budget.
Discard pending links on abandonment and prevent reuse across sessions.
The current completed-sample increment after a successful record write
is a candidate logical boundary. It makes no claim about crash durability.
Define ownership, cancellation and writer failure behavior in a separate
interface decision before changing the scanner or session runner.

Keep the ADR-099 admission ceiling and fail closed on an unknown budget.
The 4,096-directory fixture returned from 4,102 descriptors to six after
eviction. This measures descriptor release, not kernel memory cost.
Four transient slots and eight spare slots are probe assumptions. Do not
derive production defaults from them. A retention failure alone removes
the next predecessor. A failed current observation cannot support a
positive comparison. The probe's whole-batch abort on resource failure
does not authorize changing existing sampling error behavior.

### Evidence needed to reconsider

1. **Identity and scope.** Document a kernel-backed argument for stable
   keys on simultaneously held, possibly deleted and recreated cgroups,
   including the filesystem and identifier widths in scope. Test final
   revalidation as well as inter-sample comparison. Repeat on additional
   kernels and real Docker hosts covering both layouts. Include scope
   changes, permission changes and replacement during source reads.
   Record unsupported configurations explicitly. Any false match rules
   out that configuration until explained and corrected.
2. **Session integrity.** In an isolated harness exercise serialization
   failure, output rejection, interrupted writes, cancellation, successful
   commit, gap recovery and repeated sessions. Assert no stale predecessor
   and descriptor return to baseline after every abort and retry, including
   mount rebinding. Keep ENFILE injection isolated. A simulated failure
   does not establish host-wide behavior.
3. **Resource envelope.** Measure full scanner and writer peaks with
   representative distinct live cgroups, concurrent opens, reduced limits,
   zero retention and eviction. Include kernel memory and latency against
   a no-retention control. Justify configured capacity, transient demand
   and reserve separately before proposing any default.
4. **Consumer compatibility.** Require separate owner decisions for module
   contracts and portable evidence before integration. Preserve schema 1
   and 2 replay, mixed catalogs, ADR-072 grouping and existing text and
   JSON output. Require golden replay and boundary cases for trends,
   forecasts and evaluation, including pending holdouts. Never reconstruct
   missing relations from the replay host or infer them from memory drops.

### Consequences

The existing observation-based results can still span an unobserved
restart. This decision cannot repair historical artifacts. The next
useful investigation is the live-key guarantee and its support matrix.
If no defensible guarantee is available, retain `Unknown` and reassess
the value of change-only evidence before investing in integration.

## ADR-101: Require configuration evidence before accepting cgroup endpoint matches

- **Status:** Approved
- **Baseline:** `main` at `8af865ba35bbc848e70972ca840f8d703df0f3b1` after PR #138.
- **Scope:** Interpret the live-key requirement in ADR-099 and ADR-100.
  No live configuration, implementation, interface, artifact, CLI,
  analysis behavior or release change is approved by this decision.

### Decision

Accept overlapping directory references as a conditional argument for
endpoint identity. Require both a reviewed configuration and evidence
from the actual pair before permitting a future live `Matched` result.
Keep the set of qualified configurations empty today. The probe remains
unchanged and ADR-100's deferral remains in effect.

A match would mean that two adjacent accepted observations of the same
canonical ID and exact path in one session refer to the same cgroup
directory at their checked endpoints. It would say nothing about continuous
path binding, Docker execution, worker lifetime or atomic metric collection.

### What PR #138 establishes

The [kernel identity analysis](https://github.com/Gojko-Reljic/MemOptima/blob/8af865ba35bbc848e70972ca840f8d703df0f3b1/experiments/cgroup-identity/KERNEL_IDENTITY.md)
compares kernfs in upstream v5.10, v6.1, v6.12 and v6.18. Only v6.12
received the full VFS trace. The argument has three premises.

1. Within one kernfs root, distinct published nodes cannot occupy the
   same allocator slot at the same time.
2. An open directory retains its inode and the inode retains its node.
   Removal from lookup does not release the slot while that reference
   survives. Being unable to open a metric relative to a detached
   directory is compatible with this lifetime.
3. The inode number returned to the collector preserves the slot bits.
   Equal numbers therefore imply equal slots under the reviewed mapping.

With all three premises, a distinct replacement with the same number
would have to occupy a slot still held by the previous node. Closing
the old handle before the new open removes that contradiction. The
argument needs no assumption that a generation counter never wraps.
It cannot distinguish a temporary A-B-A substitution that restores the
original A. That case has equal endpoints even with perfect identity.

### Configuration evidence

For each candidate, record the exact kernel build and corresponding
source revision, downstream patches, relevant build options, kernel and
process ABI, filesystem and mount topology, namespace access, Docker
layout, and the collector's open flags and metadata conversion. Keep
this evidence in the technical review, outside portable sample records.

| Candidate | Evidence missing before qualification |
|---|---|
| Reviewed upstream tags | Tie the running build to reviewed sources and verify the full reference and number path on that build. |
| Fedora 7.3.11-200.fc44.x86_64 | Obtain matching distribution sources and patches. Header projection and one host's churn results cannot establish release behavior. |
| Native narrow kernel | Verify preservation of all slot bits through the kernel and collector and run native controls. |
| Compat process on a wide kernel | Check the actual statx ABI and storage separately from kernel inode width. |
| Other builds, layouts or remapped views | Establish the same premises and scope checks independently before claiming coverage. |

Require an explicit review of how a future collector recognizes a
qualified configuration at runtime. Reject a release string, architecture,
successful syscall or collision-free run as sole evidence. A changed
build or deployment outside reviewed coverage returns to unqualified
status until reviewed. A confirmed collision between distinct nodes
under valid overlap disqualifies the affected configuration immediately.
Do not infer eligibility for neighboring versions.

### Evidence for one pair

Apply ADR-099's ordering and resource bounds. Distinguish the following
two comparisons even when both use the same device and inode fields.

1. **Validate each observation.** Resolve from the pinned cgroup2 root,
   collect relative to the fresh read anchor and resolve again with that
   anchor still open. Check the same mount ID domain and the lookup
   thread's mount and cgroup namespaces. Validate returned statx masks,
   stable metadata and scope at both resolutions. A failed or conflicting
   final resolution invalidates this candidate for verified history.
2. **Compare adjacent observations.** Keep the previous committed read
   anchor continuously open through validation and comparison with the
   current read anchor. Verify ownership and recheck the prior key.
   A reopened pathname, a cached number or a recycled descriptor cannot
   supply overlap. Require unambiguous consecutive sample sequences,
   identical canonical ID and path, and the same validated scope.

The following outcomes describe internal reasoning only. Apply the first
applicable row. A baseline always requires independent endpoint validity,
retention within budget and successful sample commit.

| Condition | Relation | Effect on history |
|---|---|---|
| Scope lost or unverifiable | Unknown | Invalidate all affected links. Reestablish scope before starting fresh. |
| Missing, duplicate or invalid current candidate | Unknown | Drop this key's predecessor. Do not retain this candidate. |
| Gap, eviction, lost prior handle or inconsistent prior metadata | Unknown | A valid current endpoint may start fresh. |
| Comparable stable keys differ | Changed | Start a new window if the current endpoint qualifies. |
| Equal keys without configuration evidence or overlap proof | Unknown | Never extend a verified window. |
| Equal keys with every premise and pair check satisfied | Matched | May link this pair subject to independent metric and epoch rules. |

A failed sample commit discards pending comparisons and invalidates
affected links. If only retention for the next scan fails, preserve an
otherwise valid committed comparison and leave no successor baseline.
A match cannot bridge a missing sample or override a counter reset.
The experimental probe's equal live keys remain `Unknown`. Fixture
matches provide controls only. This decision does not introduce a
change-only production mode.

### Order of further work

1. Audit the exact reference host build first. Document the source of
   each premise and how to identify that build. Stop qualification if
   the source or runtime mapping cannot be established.
2. For configurations that pass review, repeat independent live controls
   across hosts and both Docker layouts. Keep A open across verified
   deletion and recreation, confirm distinct objects independently of
   the key under test, and compare before closing A. Include stable A,
   worker replacement, post-close reuse controls and restored paths.
   Exercise rebinds, namespace changes, missing metadata and permission
   loss at both comparison points. Record failures as well as successes.
3. Submit the evidence for a separate owner decision on the exact
   configurations, exclusions and recognition mechanism. An unresolved
   premise leaves equality unknown. Additional repetitions alone cannot
   close a source-level gap.
4. Before production integration, independently satisfy ADR-100's session
   commit, failure recovery, resource and consumer requirements. Obtain
   owner approval for module boundaries before implementation and for
   portable encoding and analysis contracts before exposing results.
   Preserve schema 1 and 2 replay and all existing reports.

If no configuration qualifies, retain existing observation-based behavior.
Historical sessions still cannot identify an unobserved restart. No
host-dependent conclusion may be reconstructed during replay.

## Pending decisions

No decisions are pending.

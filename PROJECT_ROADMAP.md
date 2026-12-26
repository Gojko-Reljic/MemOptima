# MemOptima Product Roadmap

MemOptima is a local, read-only C++23 tool for observing Linux memory use and analyzing
Docker workloads on cgroup v2. The next priority is to verify the optional trend report
against signals already recorded by schema 2.

This roadmap sets priorities. Future version numbers are planning targets. Each change
to the evidence format, CLI output, public API or module boundaries requires a decision
in [DECISIONS.md](DECISIONS.md) and explicit owner approval before implementation.
The [project rules](AGENTS.md) apply throughout.

## Stable baseline — v0.12.1

Sampling defaults to schema 1. Operators can select schema 2 with `--schema-version 2`
to record additional composition, swap, pressure and event data. All four offline
consumers accept both versions. Version-1 manifests can select both kinds of sessions.

| Command | Current behavior |
|---|---|
| `inspect evidence` | Reports the recorded evidence with schema-specific details. |
| `forecast evidence` | Groups by canonical Docker ID within one artifact and estimates a possible crossing of a stable finite `memory.max` from `memory.current`. |
| `trends analyze` | Tracks the canonical ID and exact cgroup path across compatible sessions. A schema change alone does not end an epoch. |
| `forecast evaluate` | Compares forecasts with persistence at fixed horizons. Each forecast origin and holdout must share an epoch and a session. |

A limit crossing estimate includes potentially reclaimable cache. It cannot establish
that an OOM event will occur or that an application leaks memory. The tool leaves
host and container settings unchanged.

See the [patch scope](docs/0.12.1-scope.md), [release notes](docs/releases/0.12.1-release-notes.md)
and [verification record](docs/releases/0.12.1-verification.md).

## Delivered foundations

The linked scope documents preserve the behavior and limits of each release.

| Release | Delivered capability |
|---|---|
| [0.7.0](docs/0.7.0-scope.md) | Bounded cross-session trends over explicit local manifests, with identity, continuity and evidence quality checks. |
| [0.8.0](docs/0.8.0-scope.md) | Historical forecast evaluation against a later observation, with coverage and exclusions. |
| [0.9.0](docs/0.9.0-scope.md) and [0.9.1](docs/0.9.1-scope.md) | Safe terminal rendering, provisional streaming callbacks and stricter validation of untrusted input. |
| [0.10.0](docs/0.10.0-scope.md) | Rolling forecast origins, fixed horizons and paired comparisons with persistence. |
| [0.10.1](docs/0.10.1-scope.md) | Corrections to epoch-boundary results and time-to-limit overflow handling. |
| [0.11.0](docs/0.11.0-scope.md) | Separate treatment of current conditions, cumulative history, interval events, context and insufficient evidence. |
| [0.11.1](docs/0.11.1-scope.md) | Resource bounds for scanning, records, JSON validation and retained evaluation history. |
| [0.12.0](docs/0.12.0-scope.md) | Opt-in schema 2, dual-version readers, canonical Docker IDs and shared artifact interfaces. |

### v0.12.1 — Published maintenance release

1. **Completed.** Added regression coverage and fixed discovery when an unrelated
   mount has an empty source. Malformed cgroup2 entries still fail validation.
2. **Completed.** Classified CTest cases by purpose while retaining full CI runs.
   The sampling test now handles hosts with active Docker containers.
3. **Completed.** [ADR-087](DECISIONS.md#adr-087-retain-the-public-snapshot-and-sampling-factories-and-forecast-result-aggregates)
   resolved the question deferred in ADR-085. The existing factory signatures and
   forecast result aggregates remain unchanged. No downstream migration is required.

## Near-term priorities

### v0.13.0 — Optional trend measurements (release candidate)

The [candidate scope](docs/0.13.0-scope.md) covers the implemented
`trends analyze <MANIFEST> --signals` report. Candidate verification and
publication are pending. Existing forecast models and historical sessions
remain usable without resampling.

- Estimate rates for current, anonymous, file-backed, shared and swap memory over
  actual observation times. Report the usable window for each signal. These
  measurements overlap or use separate accounting and cannot be summed as a partition.
- Derive interval pressure from changes in PSI some and full totals. Examine refault
  and major fault counter changes alongside pressure. Reject invalid intervals and
  counter resets for the affected calculation.
- Distinguish observed growth from suspected causes. File growth alone cannot establish
  that cache is reclaimable. Rising swap use alongside stalls cannot establish swap
  thrashing. Show supporting observations and allow inconclusive results.
- Preserve schema-1 trends and mixed-session continuity. Keep missing, unavailable
  and unexposed signals distinct from measured zero. Do not bridge missing evidence
  when computing a rate for an optional signal.

Before release, compare legacy results against the baseline. Exercise controlled
anonymous growth, cache and tmpfs growth, swap pressure, stable use, bursts, resets,
gaps and container recreation. Verify values, timestamps,
coverage and reasons for unavailable results against known inputs. Record
peak memory and runtime on bounded workloads.

Classification requires a separate decision under ADR-089. Approve aligned
windows, thresholds, abstention rules and acceptance criteria before adding
a classifier. Measure classification coverage, false positives, missed cases,
detection delay and abstentions on held-out labeled scenarios before claiming
diagnostic accuracy.

## From analysis to operator decisions

| Target | Planned capability | Evidence needed before release |
|---|---|---|
| 0.14.0 | Versioned JSON reports for the four offline commands and `assess containers`. Keep text as the default. | Define report versions independently of application and evidence versions. Test deterministic output, precision, unavailable values, errors, size limits and unchanged default output. |
| 0.15.0 | Compare historical observations with proposed `memory.high` and `memory.max` values offline. | Verify sample counts, observed peaks and minimum headroom for both schemas. Label duration estimates with coverage, gaps and interpolation assumptions. Replay cannot establish actual throttling or OOM outcomes under changed limits. |
| 0.16.0 | Read-only recommendations with workload identity, sessions, epochs, horizons and supporting observations. | Evaluate candidate models on comparable holdouts per workload and horizon. Aggregate skill alone cannot select a model for one container. Test regime changes and abstention when history is insufficient. |
| 0.17.0 | Run proposed `memory.high` decisions in shadow mode. Record intended actions, reasons and rollback triggers. | Demonstrate zero writes, bounded decisions and predictable behavior under stale data, restarts and oscillating pressure. Validate decisions against controlled workloads. |

## Optional control and production readiness

### v0.18.0 — Conditional active control

Active control requires a separate owner-approved security and execution design.
Keep the analytical core usable without a privileged executor. Restrict any executor
to explicitly authorized `memory.high` changes and default to dry-run.

Before enabling writes, demonstrate identity revalidation, minimum and maximum
bounds, step limits, cooldowns, hysteresis and detection of conflicting controllers.
Test audit records, crash recovery and rollback without overwriting newer external
changes. Measure application latency separately from PSI. Shadow observations
alone cannot validate the effects of real interventions.

### v0.19.0 — Distribution and compatibility

Define support and migration policies for historical evidence, CLI behavior, JSON
reports and the public C++ surface. Exercise CPack archives, Debian and RPM packages
on the supported distribution matrix. Verify checksums, contents, installation,
upgrades and removal before automating release distribution.

### v1.0.0 — Stable local release

Publish the supported contracts and known limitations. Require reproducible
compatibility, accuracy, resource and installation results for the supported
feature set. A read-only release with simulation and advice can proceed if active
control remains experimental or deferred.

## Longer-term directions for 1.x

These are research and integration options. Each needs its own scope, security
review and owner decision. The milestones below have no fixed release dates.

| Horizon | Direction | Question to resolve |
|---|---|---|
| 1.1 | Kubernetes CRI, Podman and rootless cgroup v2 discovery | How should identity survive restarts, pod replacement, namespaces and runtime changes? |
| 1.2 | Process correlation and optional eBPF diagnostics | What attribution is defensible with bounded overhead, limited privileges and missing events? |
| 1.3 | Fleet export, OpenTelemetry and Prometheus | How can transport preserve provenance and tenant isolation without adding host identifiers to local artifacts? |
| 1.4 | Change-point detection, seasonal models and prediction intervals | Do new models improve held-out accuracy and calibrated coverage across workload regimes? |

## Review and release gates

- Keep core code in C++23. Preserve behavior outside approved changes and maintain
  independently testable modules with bounded resource use.
- Require proportionate unit and integration tests, formatting, static analysis,
  sanitizers, Release memory-safety checks, installation and authorized Docker checks.
- Require green quality checks, an applicable CodeQL result, independent review and
  owner approval before merge. Only the documented, explicitly approved solo-maintainer
  exception in [AGENTS.md](AGENTS.md) can substitute for unavailable independent review.
  Request automated review when available and record any service or quota limitation.
- Record verification against the exact candidate. Compare the final tree with that
  candidate and repeat affected checks. Obtain separate owner authorization for
  signing and pushing a release tag and for publishing the release.

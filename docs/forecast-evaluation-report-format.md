# Forecast Evaluation Report Format

## Purpose

`memoptima forecast evaluate <MANIFEST>` replays explicitly selected local evidence artifacts and
evaluates the shared linear `memory.current` model at fixed horizons: `1m`, `5m`, `15m`, and `1h`.
It is read-only. It does not predict OOM events, diagnose memory leaks, recommend limits, or change
a host, container, or cgroup.

## Input compatibility

A version-1 manifest can select any combination of version-1 and version-2 sessions.
Each artifact must use one version throughout. Both versions use the same canonical Docker
ID, cgroup path, sample times and projected `memory.current` values. A missing current
value affects the epoch. A valid unavailable, unlimited or changing `memory.max` does
not affect evaluation. All signals still undergo validation before a report is emitted.
The model includes potentially reclaimable file cache in `memory.current`.

## Checking evidence versions

The human-readable report omits schema labels so equivalent observations at the same
paths produce identical output. Each session still has its own forecast origins and
holdouts, regardless of schema version.

`manifest_version` describes the manifest itself. From the manifest directory, run
`memoptima inspect evidence <ARTIFACT>` for each listed path and read the
`Schema version` line. Keep the original artifacts with the manifest. Inspecting
replacement files cannot establish which versions an earlier evaluation used.

## Rolling-Origin Method

An origin requires at least three continuous observations spanning ten seconds. The model receives
only observations at or before that origin. For every horizon, the evaluator selects the nearest
same-epoch holdout whose elapsed time is within
`min(requested sampling interval / 2, horizon / 10)`, then projects to that holdout's actual time.
No evaluation crosses a session boundary.

An epoch keeps at most 256 origins through deterministic streaming decimation. The first eligible
origin is retained. Each epoch and horizon needs at least three evaluated origins for metrics.

## Table Output Contract

Rows sort by full container identity, epoch, and numeric horizon duration. An epoch that cannot be
forecast receives one row with `HORIZON` set to `N/A`; otherwise it has one row per horizon.

```text
CONTAINER ID  CGROUP PATH       EPOCH  HORIZON  ORIGINS  MAE         BIAS       STATUS                       UNDERLYING STATUS  CLOSURE REASON
a1b2c3d4e5f6  /docker/example       1  1m 00s        12  1.25 MiB   +0.25 MiB  excluded incomplete session  evaluated          container not observed continuously
```

Text columns are left-aligned and numeric columns are right-aligned. A width is never less than its
header. Columns use two spaces, and `CLOSURE REASON` has no trailing padding. Byte values use IEC
units and two decimals. `N/A` represents an unavailable value. `STATUS` is the primary final
disposition. `UNDERLYING STATUS` is `N/A` unless a primary exclusion masks the otherwise applicable
stable status. `CLOSURE REASON` is `N/A` for a normal session-end closure and otherwise records why
the epoch ended early.

## Horizon Aggregates

For each horizon the summary reports equally weighted qualifying epochs:

| Metric | Meaning |
|---|---|
| `MAE` | Mean epoch model absolute error in bytes. |
| `persistence MAE` | Mean epoch error of predicting the origin value unchanged. |
| `bias` | Mean epoch signed error, predicted minus actual. |
| `relative MAE` | Mean epoch error relative to memory used at each origin, with a 1 MiB denominator floor. |
| `skill` | `1 - geometric mean(max(model MAE / persistence MAE, 1e-6))`. Positive is better than persistence. |

Epochs with zero persistence error remain in byte and relative metrics. They are excluded from
skill and separately counted as `persistence exact/model exact` or `persistence exact/model error`.
Skill is `N/A` when no epoch can contribute. An incomplete source session overrides every other
epoch or horizon status, including `horizon below sampling interval`.

## Stable Statuses

| Status | Meaning |
|---|---|
| `evaluated` | The epoch and horizon have at least three valid paired origins. |
| `excluded incomplete session` | Source evidence lacks a completed session lifecycle. |
| `insufficient observations` | Fewer than three observations exist in the epoch. |
| `insufficient observation window` | Observations span less than ten seconds. |
| `historical memory.current unavailable` | `memory.current` is unavailable after the epoch has begun. |
| `horizon below sampling interval` | The requested sampling interval is longer than that horizon. |
| `horizon not aligned with nominal interval` | No actual holdout was found and no positive nominal interval multiple falls within the horizon tolerance. |
| `holdout observation unavailable` | No compatible same-epoch holdout exists. |
| `insufficient origins` | Fewer than three origins have compatible holdouts. |
| `numeric result unavailable` | A model projection cannot safely be represented. |

An incomplete source session assigns `excluded incomplete session` as the primary status to every
row in that session and preserves the otherwise applicable status in `UNDERLYING STATUS`. Summary
status counts use only the primary status.

A nominal-interval result is not a claim that a compatible timestamp is impossible. Actual capture
timestamps remain authoritative: an observed holdout within tolerance is evaluated even when it
does not match the declared sampling cadence.

## Stable Closure Reasons

| Closure reason | Meaning |
|---|---|
| `container not observed continuously` | The identity is absent from a later sample. |
| `historical memory.current unavailable` | `memory.current` became unavailable after available observations. |
| `non-increasing timestamps` | A later observation did not advance time. |

An early closure does not discard origin and holdout pairs that were already valid inside the epoch.
The rows retain their per-horizon outcomes and can contribute to aggregates. Closure provenance is
separate from an incomplete-session exclusion and its underlying result.

## Empty Analysis and Exit Codes

An otherwise valid empty analysis prints `No forecast evaluation epochs found in manifest.` and
returns `0`. Exit code `1` means loading, replay, analysis, formatting, or output failed. Exit code
`2` means invalid command syntax.

## Limits and Non-goals

The evaluator accepts the manifest's maximum 128 artifacts and bounds active epochs to 1,024,
result epochs to 4,096, and result rows to the epoch limit times the number of horizons. A limit
failure is atomic; no partial report is emitted. JSON evaluation output, configurable horizons,
time-to-limit accuracy, confidence intervals, anomaly detection, and leak detection are deferred.

# Trend Report Format

## Purpose

`memoptima trends analyze <MANIFEST>` reads the explicitly selected local evidence artifacts named
by a manifest and reports cross-session `memory.current` behavior for every container observation
epoch. The command is read-only. It does not diagnose a memory leak, predict an OOM event, or change
the host, containers, or cgroups.

## Checking evidence versions

A version-1 manifest can select version-1 sessions, version-2 sessions or both. Each
artifact must use one schema throughout. A change of schema between sessions alone
does not start a new epoch. The default report omits schema labels so equivalent
observations at the same paths produce identical output.

To check the schema of each input, run `memoptima inspect evidence <ARTIFACT>` from
the manifest directory for each listed path and read the `Schema version` line.
`manifest_version` describes the manifest itself. Keep the original artifacts with
the manifest because later inspection reads the files as they exist at that time.

## Table Output Contract

One row represents one observation epoch. The columns are emitted in this order:

```text
CONTAINER ID  CGROUP PATH           EPOCH  SAMPLES  WINDOW  QUALITY                     RATE  TIME TO LIMIT  STATUS
a1b2c3d4e5f6  /docker/a1b2c3d4e5f6      1       12  1m 00s  continuous           +1.25 MiB/s        14m 20s  available
b7c8d9e0f1a2  /docker/b7c8d9e0f1a2      1        2     10s  sparse (incomplete)          N/A            N/A  sparse evidence
```

`CONTAINER ID`, `CGROUP PATH`, `QUALITY`, and `STATUS` are left-aligned. `EPOCH`, `SAMPLES`,
`WINDOW`, `RATE`, and `TIME TO LIMIT` are right-aligned. Every width is at least the matching header
width and expands to the longest value in the result. Columns use two spaces between them, and no
trailing padding follows `STATUS`. The full cgroup path is retained. Docker ID prefixes contain at
least twelve characters and extend as needed to remain unambiguous within one result.
Rows preserve the deterministic epoch order supplied by the analysis result.

## Column Semantics

`RATE` uses signed IEC units per second with two decimal places, such as `+1.25 MiB/s` or
`-512.00 KiB/s`. A displayed zero never has a negative sign. An unavailable rate is `N/A`.

`WINDOW` and available `TIME TO LIMIT` values use operational durations: `< 1s`, whole seconds,
`Xm YYs`, `Xh YYm`, or `Xd YYh`. Every displayed unit rounds down. An unavailable time-to-limit
value is `N/A`.

`QUALITY` is `continuous`, `sparse`, `continuous (incomplete)`, or `sparse (incomplete)`.

| STATUS | Meaning |
|---|---|
| `available` | A continuous epoch has a stable finite maximum, an available positive rate, and a representable estimate. |
| `insufficient observations` | Fewer than three eligible observations are available for a rate. |
| `insufficient observation window` | Eligible observations span fewer than ten seconds. |
| `sparse evidence` | An observation gap exceeds the approved continuity threshold. |
| `non-positive growth` | The available rate is zero or negative. |
| `unlimited memory.max` | `memory.max` is unlimited, so no limit-crossing estimate is applicable. |
| `unavailable memory.max` | `memory.max` is unavailable, so no limit-crossing estimate is available. |
| `at or above memory.max` | The latest observed memory is already at or above the finite maximum. |
| `estimate out of range` | The calculated duration cannot be represented safely. |

## Empty Analysis

When analysis succeeds but finds no container observation epochs, the command writes:

```text
No container observation epochs found in manifest.
```

It writes no table header and returns exit code `0`.

## Optional signal report

`memoptima trends analyze <MANIFEST> --signals` adds two sections around the
unchanged default output. The global help lists the flag after the path.
Only the final argument can enable details. A single `--signals` argument
after `analyze` is a filename.

1. **Sessions** lists every session in replay order, including empty ones.
   `entry` is the position in the original manifest. Both indices start at one.
   Each line gives the replayed schema, UTC start, requested interval in
   milliseconds and whether the session was incomplete.
2. **Memory trends** contains the default table or empty message. An empty
   report ends here.
3. **Signal details** has one block per row, with the same ID prefix,
   epoch number and escaped path. The path retains trailing spaces.
   `session` and `sample` identify the last observation with available current
   memory. A complete endpoint session can follow an incomplete one.

For example, the last five seconds of an epoch might show

```text
psi_some delta_us=250000 stall=5.00% status=available
  n=2 first=2026-01-01T00:00:05.000Z last=2026-01-01T00:00:10.000Z elapsed_ms=5000 break=none
```

Each measurement includes its observation count, UTC endpoints, elapsed
milliseconds and the reason its window started. A missing endpoint has no
support. A single observation repeats its timestamp. A new epoch, session,
absent identity, sequence gap, sparse gap or missing measurement starts a fresh
window. A gauge retains the break reason for its run.

- `anonymous`, `file_backed`, `shmem` and `swap` use the latest contiguous run
  within the endpoint session and epoch. Each rate needs three observations
  spanning at least ten seconds. `matched_current` fits current memory on exactly
  that run. Its status is independent of the gauge rate. The table covers the
  whole epoch. Do not sum these rates. File accounting includes shared memory.
- `psi_some` and `psi_full` use the last adjacent pair of cumulative stall
  totals independently. `delta_us` is the exact difference between the
  recorded totals. `stall` estimates the percentage of the capture interval
  spent stalled as `100 * delta_us / (elapsed_ms * 1000)`. A small positive
  delta may display as `0.00%`. Neither interval describes the entire epoch.
- `refault_anon`, `refault_file` and `major_faults` show exact count changes
  over the last adjacent pair. A decrease in any cumulative counter yields
  `counter_reset` with both timestamps retained. The next pair can use the
  newer value as its baseline.

`available` includes observed zero. Missing values display as `N/A` with
`absent_in_v1`, `not_exposed` or `unavailable`. Other reasons include
`insufficient_observations`, `insufficient_duration`, `invalid_interval`
and `numeric_out_of_range`. These measurements alone cannot establish
reclaimability, swap thrashing or imminent OOM.

### Reading PSI estimates

The sampler records UTC timestamps after scanning containers. The time
between captures can differ from the time between individual PSI reads.
Changes in scan duration or clock adjustments can bias the estimate in
either direction, even when the status is `available`.

The PSI status describes the percentage. For example, a delta one microsecond
longer than a five-second capture interval produces this line.

```text
psi_some delta_us=5000001 stall=N/A status=invalid_interval
```

The excess alone cannot establish its cause. A numeric range failure while
computing the percentage also preserves the delta (`numeric_out_of_range`).
Without an eligible pair, including a reset or nonpositive duration, both
numbers remain `N/A`.

Consumers migrating from 0.13.0 should read the two fields independently.
In C++, check `TrendPressureResult::stall_percent` before dereferencing it
even when `delta_us` is present. Code that needs both can require `available`.

## Exit Codes

| Code | Meaning |
|---:|---|
| `0` | Analysis and report output succeeded, including valid but unavailable or empty results. |
| `1` | Manifest loading or parsing, catalog, evidence replay, analyzer processing, or report output failed. |
| `2` | Command syntax or arguments are invalid. |

Analysis failures produce no partial report. A write or flush failure can leave
a partial report on stdout. Both reports are human-readable. No machine-readable
output contract is defined.

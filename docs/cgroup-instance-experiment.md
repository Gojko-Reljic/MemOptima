# Cgroup instance continuity experiment

## Scope

This manual study follows [ADR-098](../DECISIONS.md#adr-098-distinguish-observation-continuity-from-container-lifecycle-continuity)
at `e37c743`. A directory handle can anchor reads to a particular cgroup
during collection. It cannot certify uninterrupted Docker execution.
The measurements below apply to one host and do not define a wire format
or change analysis of existing evidence.

## Reproduction

Use an unprivileged user on an isolated Linux test host with Python 3.10+,
a local rootful Docker daemon on the standard Unix socket, unified cgroup v2,
the systemd driver and a trusted local Alpine image. The Docker user must
already have permission to control the daemon. The filesystem controls run
without Docker. Run from the repository root.

~~~sh
python3 -B tests/experiments/cgroup_failure_controls.py
python3 -B tests/experiments/cgroup_instance.py --local-image alpine:3.24.4
python3 -B tests/experiments/cgroup_instance.py --local-image alpine:3.24.4 --costs
~~~

These opt-in probes run outside CTest. The Docker probe creates temporary
containers without networking, image pulls or host mounts. It limits each
to 96 MiB and 16 processes, drops capabilities and uses a read-only root.
It forcibly restarts or stops only its own containers and removes them on
normal completion or exception. Abrupt termination can leave containers
behind. Run the two Docker commands sequentially. The cost probe temporarily
opens up to 4,096 directory descriptors in its own process.

## Method

The reference host ran Linux 7.3.11-200.fc44.x86_64, Docker 29.10.2 and
Alpine 3.24.4. The probe checks the host PID's unified cgroup membership
against the expected Docker scope. Docker operations and the pair of
`StartedAt` and host PID provide execution evidence independent of directory
metadata. A shell running as PID 1 replaces its child on exit. The child PID
inside the container distinguishes worker replacement from Docker restart.

The directory key is `(st_dev, st_ino)` within the same host and mount context.
For each transition the probe caches a pathname stat and keeps an
`O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC` descriptor open. It reads
`memory.current` relative to the old handle before the transition, opens the
current path again afterward, reads relative to that fresh handle, compares
both keys and attempts another read through the old handle. It also checks
the cached key against the final pathname stat. A separate restart series
holds no descriptor across the transition to avoid relying on pinning effects.

## Results

Counts below describe one run. Each row represents ten transitions of a
single container. The visible gap case requires an explicit ENOENT from
the scope path before starting the container again.

| Operation | Docker execution changed | Cached key changed | Held vs fresh key differed | Read through old handle |
|---|---:|---:|---:|---|
| Write 4 MiB in shared memory | 0 | 0 | 0 | 10 succeeded |
| Replace worker under surviving PID 1 | 0 | 0 | 0 | 10 succeeded |
| Docker restart between observations | 10 | 10 | 10 | 10 ENOENT |
| Docker stop, observe absence, start | 10 | 10 | 10 | 10 ENOENT |

The old handle's own key remained stable in all 40 trials. A successful
fstat alone would have missed all 20 replacements. Reopening the same
path resolved a new instance in each case. The unpinned series observed
11 distinct keys across ten restarts. Two simultaneously running containers
also had distinct paths and keys. That control changes the Docker ID too.

Against the controlled execution changes, both key comparisons produced
zero observed false positives in 20 negative controls and zero observed
misses in 20 positive controls. These comparisons share observations.
The experiment does not estimate population error rates or demonstrate
superiority of either detector. Both missed every worker replacement if
interpreted as process detectors. Unchanged ID and path alone missed all
ten direct restarts. The original instance's removal was inferred from
the path and handle observations, without a separate kernel event trace.

The OOM counter stayed equal across the transitions. The page fault counter
increased during the controls and decreased across the execution changes.
The probe itself runs commands inside the container, so it perturbs fault
counts. Neither equal totals nor a particular ordering proves identity.

## Failure controls

On an ordinary temporary filesystem the unprivileged probe observed
ENOENT for a missing directory, EACCES for a non-searchable parent and
EMFILE with a process-local soft limit of 32. It restored the limit and
closed its handles. A failed lookup provides no replacement key. Report
such observations as unknown in any future verified mode.

A controlled A-B-A rename placed a different directory at the observed
path and then restored the original. A pathname read saw B while a read
through the retained handle still saw A. Both endpoint keys matched.
This demonstrates how mixing pathname reads can evade endpoint checks.
It is a filesystem control, not a claim that Docker performed this sequence.
Even descriptor-relative reads of different files occur at different times.

## Collection cost

The final run rotated the order of three Python operations on the same
warm cgroup, discarding one warm-up batch per operation. Each of the 21
measured batches comprised 1,000 reads of `memory.current` including
integer conversion. Times are microseconds per read, summarized across
batch means (p95 is the 20th ordered mean).

| Operation | Median | p95 |
|---|---:|---:|
| Path read | 28.67 | 38.79 |
| Path stat against cached key, then path read | 36.88 | 49.08 |
| Open fresh directory, fstat both handles, relative read, close fresh | 25.61 | 36.95 |

The different Python and path resolution costs prevent attributing the
difference to a single syscall. The relative variant omits a final path
recheck. These figures do not predict C++ throughput or full scan latency.

The process soft descriptor limit was 524,288. The probe opened the same
directory repeatedly up to the sampling limit of 4,096 containers.

| Handles held | Open descriptors | FDSize | Process RSS (KiB) |
|---|---:|---:|---:|
| 0 | 3 | 64 | 18,048 |
| 64 | 67 | 128 | 18,048 |
| 512 | 515 | 1,024 | 18,056 |
| 4,096 | 4,099 | 8,192 | 18,180 |
| After closing | 3 | 8,192 | 18,420 |

The open count returned to baseline. FDSize records allocated slots.
RSS includes Python allocations and measurement noise. It excludes kernel
object costs and cannot establish a per-cgroup memory budget. A host with
a soft limit of 1,024 could not retain 4,096 handles in one process.

## Recommendations for ADR-099

1. Investigate binding every read in a sample to a single freshly opened
   directory. Compare against a retained handle in the same scope when
   available. Revalidate the path before publishing the sample. Reject
   mixed provenance on replacement and never retry one failed field using
   an unverified pathname. An anchor reduces path ambiguity without
   guaranteeing atomic snapshots or detecting all intermediate events.
2. Keep the claim limited to cgroup identity at the observation endpoints.
   Docker execution identity would need independent runtime evidence.
   Do not persist raw host identifiers or infer continuity across mounts,
   boots or sessions from a numeric inode. Test reuse under churn, mount
   changes and resource exhaustion on more hosts before selecting a design.
3. Budget descriptors against the actual soft limit with headroom for
   transient reads and unrelated work. Retire absent identities and close
   handles on every exit. If a handle is evicted or a sample lacks evidence,
   preserve uncertainty across the gap. A cache miss cannot establish a
   fresh instance or certify continuity.
4. Keep collection feasibility separate from the public contract. Define
   comparison scope, missing evidence, old-artifact behavior and consumer
   boundaries in approved decisions before implementing any new mode.
   Schema 1 and 2 cannot recover this evidence retrospectively.

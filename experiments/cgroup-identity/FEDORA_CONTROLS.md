# Live cgroup endpoint controls on the audited Fedora kernel

[ADR-101](../../DECISIONS.md#adr-101-require-configuration-evidence-before-accepting-cgroup-endpoint-matches)
follow-up on MemOptima `ac2da2c`. The [runner](fedora_controls.py) uses the
unchanged experimental probe. The results below describe one completed run
on one host, separate from the earlier [boundary experiments](BOUNDARIES.md).

## Host and preconditions

- Fedora kernel `7.3.11-200.fc44.x86_64`, Docker 29.10.2, rootful local
  daemon, unified cgroup v2 with the systemd driver.
- Recorded GNU build ID `75be87450e5360c6bd872c6ce335b466ca83f591`.
  Both the running kernel notes and the ELF extracted from the boot image
  matched the [source audit](FEDORA_KERNEL_AUDIT.md) before container creation.
  The runner expects one GNU build ID per source. It does not repeat the
  package signature, patch or configuration audit.
- Local Alpine 3.24.4 image ID
  `sha256:f59abe656b692d901e184be3445e084786602108599d2a51d229c0f5a48c71bf`.
  The controller checks the image by ID and uses the same ID for creation.

## Independent observations

The [Docker helper](../../tests/experiments/cgroup_instance.py) checks the
running PID's host membership in the expected systemd scope. Changes to
the Docker start time and PID tuple corroborate a new execution. These
values alone cannot establish that the directory was replaced.

For each replacement the controller keeps a separate readable directory
handle A open. A starts with a positive link count and a readable
`memory.current`. While A remains open, the controller opens B at the
same path and checks that B is linked and serves the metric. A now has
zero links and a fresh relative open of the metric fails with ENOENT.
The five explicit stop/start cycles also require an ENOENT lookup of
the directory itself before Docker starts the container again.

Only after these checks does the controller compare the device and inode
numbers. This avoids using key inequality as the criterion for declaring
a replacement. Link count and metric availability are observations on
this kernel, not a portable lifecycle interface. The old node can still
exist while the name has been removed. The test makes no claim that its
memory has been freed.

## Results

| Control | Observed probe behavior |
|---|---|
| First scan with the container, then a stable scan | Unknown:first then Unknown:equal |
| Replace the child worker while PID 1 and Docker start time remain stable | Worker PID changed. Unknown:equal |
| Five direct restarts between consecutive scans | 5/5 Changed |
| Five stop/start cycles between consecutive scans | 5/5 Changed, with path absence observed during each stop |
| Restart after metric reads but before final path resolution | Unknown with ESTALE, zero retained anchors. Next scans returned Unknown:first then Unknown:equal |
| Reduce retention capacity to zero, then restart | Prior anchor evicted. First scan after restart returned Unknown:first then the next returned Unknown:equal |
| Switch mount namespace during collection | EXDEV abort and another EXDEV abort on retry |
| Switch cgroup namespace during collection | EXDEV abort and another EXDEV abort on retry |

Across all twelve replacements the retained key stayed stable and the
fresh key differed. Only ten were eligible between-scan comparisons.
The two additional cases check invalidation and loss of history.
The independent controller still held its own witness across the restart
after eviction. The probe had no predecessor. This exercises deliberate
cache eviction, not unexpected closure or descriptor-number reuse.

The namespace controls use separate probe processes and the existing
[linker hook](boundary_hooks.cpp). The controller stays on the host.
Each probe starts in private namespaces and switches one namespace on
the fourth memory.stat open for the live candidate. The namespace change
was verified through procfs. Both aborts in each process returned to
the six-descriptor baseline. The normal probe also returned to six after
failed revalidation, eviction and the final empty scan.

## Reproduction

Run from the repository root as an unprivileged user on the audited
build. Use Python 3.10+, GCC with C++23, GNU ld, Bash, matching kernel-devel,
binutils, zstd, procfs, sysfs and util-linux unshare. The account must
have access to the boot image and local Docker socket at
`/var/run/docker.sock`. The specified image must already exist locally.
User, mount and cgroup namespace creation must be permitted.

The last command creates one temporary container with networking disabled,
a read-only root and bounded memory and process counts. It replaces its
worker, force-restarts or stops and starts that container and removes it
on normal completion or handled failure. It does not select an existing
container. Do not run during unrelated host or daemon reconfiguration.

```bash
set -euo pipefail
d=experiments/cgroup-identity
b=build/verify-141
mkdir -p "$b"
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror "$d/probe.cpp" -o "$b/probe"
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic -Werror "$d/probe.cpp" "$d/boundary_hooks.cpp" -Wl,--wrap=openat -o "$b/instrumented"
python3 -B "$d/fedora_controls_test.py"
python3 -uB "$d/fedora_controls.py" "$b/probe" "$b/instrumented"
```

A failed assertion invalidates the run. Investigate any same-scope
collision with independently observed replacement before further
qualification. A failed prerequisite is not evidence of a collision.

## Decision impact

Keep live equality Unknown. No collision was observed in this run.
The controls cannot exclude all reuse or detect every intermediate
substitution. Neither Docker execution nor worker continuity follows
from directory equality. The independent host and cgroupfs layout,
runtime recognition of reviewed builds, permission and missing-metadata
controls at both comparison points, and the remaining ADR-100 integration
requirements are still outstanding. No production setting changes here.

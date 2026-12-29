"""Manual ADR-098 experiment on a local Docker host with cgroup v2 and systemd."""

import argparse
import collections
import contextlib
import errno
import json
import os
from pathlib import Path
import re
import resource
import statistics
import subprocess
import time

FLAGS = os.O_PATH | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC
ROOT = Path("/sys/fs/cgroup/system.slice")


def docker(*args):
    return subprocess.check_output(["docker", "--host", "unix:///var/run/docker.sock",
                                    *args], text=True, timeout=30).strip()


@contextlib.contextmanager
def container(image):
    # PID 1 replaces its worker when the worker exits.
    check(image and not image.startswith("-"), "Expected a local image reference")
    cid = docker("create", "--pull=never", "--network=none", "--read-only",
                 "--memory=96m", "--cap-drop=ALL", "--pids-limit=16", image,
                 "sh", "-c", "while :; do sleep 300 & echo $! >/dev/shm/next; mv /dev/shm/next /dev/shm/worker; wait $!; done")
    check(re.fullmatch(r"[a-f0-9]{64}", cid), "Expected full Docker ID")
    try:
        docker("start", cid)
        yield cid
    finally:
        docker("rm", "-f", cid)


def path(cid):
    return ROOT / f"docker-{cid}.scope"


def key(stat):
    return stat.st_dev, stat.st_ino


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


def snapshot(cid):
    state = json.loads(docker("inspect", "-f", "{{json .State}}", cid))
    directory = path(cid)
    check(state["Running"] and
          Path(f"/proc/{state['Pid']}/cgroup").read_text().strip() ==
          f"0::/system.slice/{directory.name}", "Expected unified host systemd layout")
    worker = docker("exec", cid, "sh", "-c",
                    "until test -s /dev/shm/worker; do sleep 0.02; done; cat /dev/shm/worker")
    check(worker.isdecimal(), "Missing worker PID")
    stats = dict(line.split() for line in (directory / "memory.stat").read_text().splitlines())
    events = dict(line.split() for line in (directory / "memory.events").read_text().splitlines())
    return (state["StartedAt"], state["Pid"]), worker, int(stats["pgfault"]), int(events["oom"])


def read_current(fd):
    with open("memory.current", "rb", opener=lambda name, flags: os.open(name, flags, dir_fd=fd)) as f:
        return int(f.read())


def transition(cid, case, counts):
    directory = path(cid)
    before, worker, faults, oom = snapshot(cid)
    old = os.open(directory, FLAGS)
    try:
        initial = key(directory.stat())
        check(initial == key(os.fstat(old)), "Initial identity mismatch")
        read_current(old)
        if case == "worker":
            docker("exec", cid, "sh", "-c",
                   'old=$(cat /dev/shm/worker); kill "$old"; '
                   'while [ "$(cat /dev/shm/worker)" = "$old" ]; do sleep 0.02; done')
        elif case == "restart":
            docker("restart", "-t", "0", cid)
        elif case == "stop/start":
            docker("stop", "-t", "0", cid)
            for _ in range(100):
                try:
                    directory.stat()
                except FileNotFoundError:
                    break
                time.sleep(0.02)
            else:
                raise RuntimeError("No observed absence")
            docker("start", cid)
        elif case == "steady":
            docker("exec", cid, "dd", "if=/dev/zero", "of=/dev/shm/data",
                   "bs=1M", "count=4", "status=none")
        else:
            raise ValueError(case)
        after, next_worker, next_faults, next_oom = snapshot(cid)
        changed = before != after
        check(changed == (case in ("restart", "stop/start")), "Unexpected Docker lifecycle")
        if case == "worker":
            check(worker != next_worker, "Worker did not change")
        fresh = os.open(directory, FLAGS)
        try:
            read_current(fresh)
            final = key(directory.stat())
            check(final == key(os.fstat(fresh)), "Final identity mismatch")
            held = key(os.fstat(old))
            counts["cached_key_changed"] += initial != final
            counts["held_key_changed"] += held != final
            counts["old_key_stable"] += held == initial
            try:
                read_current(old)
                counts["old_read_ok"] += 1
            except OSError as error:
                counts["old_read_" + errno.errorcode[error.errno]] += 1
        finally:
            os.close(fresh)
        counts["executions_changed"] += changed
        counts["faults_" + ("up" if next_faults > faults else
                            "down" if next_faults < faults else "equal")] += 1
        counts["oom_equal"] += oom == next_oom
    finally:
        os.close(old)


def unpinned(cid):
    # No directory descriptor survives a restart in this series.
    seen = {key(path(cid).stat())}
    changed = 0
    for _ in range(10):
        before = snapshot(cid)[0]
        initial = key(path(cid).stat())
        docker("restart", "-t", "0", cid)
        check(snapshot(cid)[0] != before, "Docker restart not confirmed")
        final = key(path(cid).stat())
        changed += initial != final
        seen.add(final)
    print("unpinned changed", changed, "distinct keys", len(seen), flush=True)


def resources(directory):
    def usage():
        fields = {}
        for line in Path("/proc/self/status").read_text().splitlines():
            if line.startswith(("VmRSS:", "FDSize:")):
                fields[line.split(":")[0]] = int(line.split()[1])
        fields["open"] = len(os.listdir("/proc/self/fd")) - 1
        return fields

    print("soft limit", resource.getrlimit(resource.RLIMIT_NOFILE)[0])
    handles = []
    try:
        for count in (0, 64, 512, 4096):
            while len(handles) < count:
                handles.append(os.open(directory, FLAGS))
            print(count, usage())
    except OSError as error:
        if error.errno != errno.EMFILE:
            raise
        print("EMFILE after", len(handles))
    finally:
        for fd in handles:
            os.close(fd)
    print("released", usage())


def benchmark(directory):
    held = os.open(directory, FLAGS)
    try:
        cached = key(os.fstat(held))

        def plain():
            return int((directory / "memory.current").read_bytes())

        def metadata():
            check(key(directory.stat()) == cached, "Unexpected change")
            return plain()

        def relative():
            fresh = os.open(directory, FLAGS)
            try:
                check(key(os.fstat(held)) == key(os.fstat(fresh)), "Unexpected change")
                return read_current(fresh)
            finally:
                os.close(fresh)

        samples = {fn: [] for fn in (plain, metadata, relative)}
        for batch in range(22):
            order = list(samples)
            for fn in order[batch % 3:] + order[:batch % 3]:
                start = time.perf_counter_ns()
                for _ in range(1000):
                    fn()
                if batch:
                    samples[fn].append((time.perf_counter_ns() - start) / 1e6)
        for fn, values in samples.items():
            print(fn.__name__, "median us", statistics.median(values),
                  "p95 batch us", sorted(values)[19])
    finally:
        os.close(held)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local-image", required=True, help="Local Alpine image with BusyBox")
    parser.add_argument("--costs", action="store_true",
                        help="Run the unpinned restart series and resource probes only")
    args = parser.parse_args()
    check(docker("info", "-f", "{{.CgroupVersion}} {{.CgroupDriver}}") == "2 systemd",
          "Requires unified systemd cgroups")
    with container(args.local_image) as cid:
        if args.costs:
            unpinned(cid)
            benchmark(path(cid))
            resources(path(cid))
            return
        for case in ("steady", "worker", "restart", "stop/start"):
            counts = collections.Counter()
            for _ in range(10):
                transition(cid, case, counts)
            print(case, dict(counts), flush=True)
        with container(args.local_image) as other:
            snapshot(other)
            check(path(cid) != path(other) and key(path(cid).stat()) != key(path(other).stat()),
                  "Distinct containers did not have distinct paths and keys")
            print("distinct paths and keys")


if __name__ == "__main__":
    main()

"""Opt-in controls for the standalone C++ probe. Docker requires --local-image."""

import argparse
import contextlib
import errno
import os
from pathlib import Path
import resource
import signal
import statistics
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def require(ok, detail):
    if not ok:
        raise RuntimeError(detail)


@contextlib.contextmanager
def probe(binary, cwd=None):
    mode = "--fixture" if cwd else "--live"
    with subprocess.Popen([binary, mode], cwd=cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          text=True) as process:
        try:
            yield process
        except BaseException:
            process.kill()
            process.wait()
            # A blocked write may have left buffered bytes after the child exited.
            with contextlib.suppress(BrokenPipeError):
                process.stdin.close()
            raise
        else:
            process.stdin.close()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
                raise
            require(process.returncode == 0, f"probe exited {process.returncode}")


@contextlib.contextmanager
def deadline(seconds):
    # This standalone Linux controller runs exchanges on its main thread.
    def expired(signum, frame):
        raise TimeoutError(f"probe exchange exceeded {seconds} seconds")

    require(seconds > 0 and not signal.getitimer(signal.ITIMER_REAL)[0],
            "expected a positive timeout and an idle real-time timer")
    previous = signal.signal(signal.SIGALRM, expired)
    try:
        signal.setitimer(signal.ITIMER_REAL, seconds)
        yield
    finally:
        signal.setitimer(signal.ITIMER_REAL, 0)
        signal.signal(signal.SIGALRM, previous)


def scan(p, seq, names, expected, cap=32, repeat=1, pause=None, abort=False, timeout=60):
    mode = "pause" if pause else "abort" if abort else "scan"
    with deadline(timeout):
        print(mode, seq, cap, repeat, *names, file=p.stdin, flush=True)
        if pause:
            require(p.stdout.readline().strip() == "ready", "missing read barrier")
            pause()
            print("resume", file=p.stdin, flush=True)
        response = p.stdout.readline().split()
    require(response[1:] == expected.split(), (seq, expected[:180], response[:10], response[-1:]))
    return int(response[0]) / (1000 * repeat)


def usage(p):
    directory = Path("/proc") / str(p.pid)
    rss = next(line for line in (directory / "status").read_text().splitlines()
               if line.startswith("VmRSS:"))
    return len(list((directory / "fd").iterdir())), int(rss.split()[1])


def live(binary, image):
    sys.path.insert(0, str(ROOT / "tests" / "experiments"))
    from cgroup_instance import container, docker, snapshot

    with contextlib.ExitStack() as stack:
        ids = [stack.enter_context(container(image)) for _ in range(4)]
        names = ["s:" + cid for cid in ids]
        cid = ids[0]
        with probe(binary) as p:
            before, worker, *_ = snapshot(cid)
            scan(p, 1, names[:1], "Unknown:first held=1")
            scan(p, 2, names[:1], "Unknown:equal held=1")
            docker("exec", cid, "sh", "-c",
                   'old=$(cat /dev/shm/worker); kill "$old"; '
                   'while [ "$(cat /dev/shm/worker)" = "$old" ]; do sleep 0.02; done')
            after, new_worker, *_ = snapshot(cid)
            require(before == after and worker != new_worker, "worker control")
            scan(p, 3, names[:1], "Unknown:equal held=1")

            def restart():
                old = snapshot(cid)[0]
                docker("restart", "-t", "0", cid)
                require(old != snapshot(cid)[0], "Docker restart not confirmed")

            for i in range(4, 9):
                restart()
                scan(p, i, names[:1], "Changed held=1")
            scan(p, 9, names[:1], f"Unknown:errno-{errno.ESTALE} held=0", pause=restart)
            scan(p, 10, names[:1], "Unknown:first held=1")
            scan(p, 11, names[:1], "Unknown:equal held=1")
            print("worker, five restarts, mid-read replacement and recovery passed", flush=True)

        for count in (1, 4):
            with probe(binary) as p:
                selected = names[:count]
                scan(p, 1, [], "held=0")
                base = usage(p)
                scan(p, 2, selected, "Unknown:first " * count + f"held={count}")
                held = usage(p)
                require(held[0] == base[0] + count, (base, held))
                seq = 3
                for cap in (count, 0):
                    status = "Unknown:equal " if cap else "Unknown:first "
                    times = []
                    for batch in range(22):
                        elapsed = scan(p, seq, selected, status * count + f"held={cap}",
                                       cap=cap, repeat=100)
                        seq += 100
                        if batch:
                            times.append(elapsed)
                    print(count, cap, "median/p95 us", statistics.median(times), sorted(times)[19])
                end = usage(p)
                require(end[0] == base[0], (base, end))
                print("fd/RSS KiB baseline, held, released", base, held, end)


def populate(directory):
    directory.mkdir(parents=True)
    for name in ("current", "max", "events", "stat"):
        (directory / ("memory." + name)).write_text("1\n")


def access_control(p, current, name):
    if os.geteuid() == 0:
        print("SKIP EACCES control because effective UID is 0", file=sys.stderr)
        return
    current.chmod(0)
    try:
        scan(p, 23, [name], f"Unknown:errno-{errno.EACCES} held=0")
    finally:
        current.chmod(0o600)


def controls(binary, root):
    fixture = root / "fixture"
    a, b = "s:" + "a" * 64, "d:" + "b" * 64
    directory = fixture / "system.slice" / ("docker-" + a[2:] + ".scope")
    populate(directory)
    populate(fixture / "docker" / b[2:])
    with probe(binary, root) as p:
        scan(p, 1, [], "held=0")
        base = usage(p)[0]
        scan(p, 2, [b], "Unknown:first held=1")
        scan(p, 3, [b, a], "Unknown:first Matched held=1", cap=1)
        scan(p, 4, [a, b], "Unknown:first Matched held=2")
        scan(p, 5, [a, b], "Matched Unknown:first held=1", cap=1)
        scan(p, 6, [a, a], "Unknown:duplicate held=0")
        scan(p, 7, [a], "Unknown:first held=1")
        scan(p, 9, [a], "Unknown:first held=1")
        scan(p, 10, [a], "aborted held=0", abort=True)
        scan(p, 11, [a], "Unknown:first held=1")
        directory.rename(root / "old")
        populate(directory)
        scan(p, 12, [a], "Changed held=1")

        def replace():
            directory.rename(root / "during")
            populate(directory)

        scan(p, 13, [a], f"Unknown:errno-{errno.ESTALE} held=0", pause=replace)
        scan(p, 14, [a], "Unknown:first held=1")
        scan(p, 15, [], "held=0")
        scan(p, 16, [a], "Unknown:first held=1")
        scan(p, 17, [a], "Unknown:first held=0", cap=0)
        scan(p, 18, [a], "Unknown:first held=1")
        directory.rename(root / "gone")
        scan(p, 19, [a], f"Unknown:errno-{errno.ENOENT} held=0")
        directory.symlink_to(root / "gone")
        scan(p, 20, [a], f"Unknown:errno-{errno.ENOTDIR} held=0")
        directory.unlink()
        (root / "gone").rename(directory)
        current = directory / "memory.current"
        current.unlink()
        current.symlink_to(directory / "memory.stat")
        scan(p, 21, [a], f"Unknown:errno-{errno.ELOOP} held=0")
        current.unlink()
        current.write_bytes(b"x" * 16385)
        scan(p, 22, [a], f"Unknown:errno-{errno.EFBIG} held=0")
        current.write_text("1")
        access_control(p, current, a)
        scan(p, 24, [a], "Unknown:first held=1")
        fixture.rename(root / "replaced")
        fixture.mkdir()
        scan(p, 25, [a], f"aborted{errno.EXDEV} held=0")
        require(usage(p)[0] == base, "descriptor leak")
        fixture.rmdir()
        (root / "replaced").rename(fixture)
    for command, expected in (
        ("scan 1 32 1 s:../escape", 2),
        (f"pause 1 32 1 {a} {a}", 2),
        ("scan 1 32 1 " + " ".join([a] * 4097), 2),
        (f"scan 1 32 1 {a}\npause 2 32 1 {a}", 1),
    ):
        result = subprocess.run([binary, "--fixture"], cwd=root, input=command + "\n",
                                text=True, capture_output=True, timeout=15)
        require(result.returncode == expected, (result.returncode, result.stderr))
        if expected == 1:
            require("ready" in result.stdout and "interrupted" in result.stderr, result)
    print("identity, ordering, invalidation, interruption and cleanup passed")


def scale(binary, root):
    names = [f"d:{i:064x}" for i in range(4096)]
    for name in names:
        populate(root / "fixture" / "docker" / name[2:])
    with probe(binary, root) as p:
        scan(p, 1, [], "held=0")
        base = usage(p)[0]
        print("baseline", usage(p))
        soft, hard = resource.prlimit(p.pid, resource.RLIMIT_NOFILE)
        require(soft == resource.RLIM_INFINITY or soft >= base + 13, "insufficient initial limit")
        retained = 0
        for seq, n in enumerate((64, 512, 4096), start=2):
            capacity = n if soft == resource.RLIM_INFINITY else min(n, max(0, soft - base - 12))
            selected = names[:n]
            initial = "Matched " * retained + "Unknown:first " * (n - retained)
            scan(p, 2 * seq, selected, initial + f"held={capacity}", cap=4096)
            retained = capacity
            expected = "Matched " * capacity + "Unknown:first " * (n - capacity)
            us = scan(p, 2 * seq + 1, selected, expected + f"held={capacity}", cap=4096)
            require(usage(p)[0] == base + capacity, "wrong retained count")
            print(n, "directories, scan us", us, "fd/RSS KiB", usage(p))
        scan(p, 10, [], "held=0")
        require(usage(p)[0] == base, "leak after eviction")
        print("released", usage(p))
        resource.prlimit(p.pid, resource.RLIMIT_NOFILE, (base + 13, hard))
        scan(p, 11, names[:2], "Unknown:first Unknown:first held=1")
        resource.prlimit(p.pid, resource.RLIMIT_NOFILE, (base + 12, hard))
        scan(p, 12, names[:2], "Unknown:first Unknown:first held=0")
        resource.prlimit(p.pid, resource.RLIMIT_NOFILE, (base + 2, hard))
        scan(p, 13, names[:1], f"aborted{errno.EMFILE} held=0")
        resource.prlimit(p.pid, resource.RLIMIT_NOFILE, (soft, hard))
        scan(p, 14, names[:1], "Unknown:first held=1")
    print("budget and EMFILE recovery passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--local-image")
    mode.add_argument("--scale", action="store_true")
    args = parser.parse_args()
    executable = args.binary.resolve(strict=True)
    if args.local_image:
        live(executable, args.local_image)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            (scale if args.scale else controls)(executable, Path(tmp))

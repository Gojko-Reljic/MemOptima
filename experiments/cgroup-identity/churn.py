"""Create empty cgroup v2 leaves in a disposable delegated user service."""

import os
import re
from pathlib import Path
import subprocess
import sys
import uuid

ROUNDS = 256
FLAGS = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC


def identity(stat):
    return stat.st_dev, stat.st_ino


def trial(leaf, retain):
    seen = set()
    reused = adjacent = 0
    leaf.mkdir()
    try:
        for _ in range(ROUNDS):
            before = identity(leaf.stat())
            seen.add(before)
            fd = os.open(leaf, FLAGS) if retain else None
            try:
                if int((leaf / "memory.current").read_text()) != 0:
                    raise RuntimeError("expected an empty test leaf")
                leaf.rmdir()
                leaf.mkdir()
                after = identity(leaf.stat())
                reused += after in seen
                adjacent += before == after
                if fd is not None:
                    if identity(os.fstat(fd)) != before:
                        raise RuntimeError("retained key changed")
                    try:
                        stale = os.open("memory.current", os.O_RDONLY, dir_fd=fd)
                    except FileNotFoundError:
                        pass
                    else:
                        os.close(stale)
                        raise RuntimeError("detached leaf still exposed memory.current")
            finally:
                if fd is not None:
                    os.close(fd)
    finally:
        if leaf.exists():
            leaf.rmdir()
    print(leaf.parent.name, "retained", retain, "replacements", ROUNDS,
          "repeated keys", reused, "adjacent matches", adjacent, flush=True)


def worker(unit):
    membership = Path("/proc/self/cgroup").read_text().strip()
    if not membership.startswith("0::/") or "\n" in membership:
        raise RuntimeError("requires unified cgroup v2")
    current = Path("/sys/fs/cgroup" + membership[3:])
    root = current.parent
    if current.name != "worker" or root.name != unit or not os.getenv("INVOCATION_ID"):
        raise RuntimeError("expected a dedicated systemd worker")
    if not re.fullmatch(r"memoptima-churn-[0-9a-f]{32}\.service", unit) or (root / "cgroup.procs").read_text():
        raise RuntimeError("unexpected service root")
    (root / "cgroup.subtree_control").write_text("+memory")
    cid = "a" * 64
    for layout, name in (("docker", cid), ("system.slice", f"docker-{cid}.scope")):
        parent = root / layout
        parent.mkdir()
        try:
            (parent / "cgroup.subtree_control").write_text("+memory")
            for retain in (False, True):
                trial(parent / name, retain)
        finally:
            parent.rmdir()


if __name__ == "__main__":
    if len(sys.argv) == 1:
        service = f"memoptima-churn-{uuid.uuid4().hex}.service"
        subprocess.run(["systemd-run", "--user", "--wait", "--pipe", "--collect",
                        "--unit", service, "-p", "Delegate=yes", "-p", "DelegateSubgroup=worker",
                        "-p", "RuntimeMaxSec=120", sys.executable, "-B",
                        str(Path(__file__).resolve()), service], check=True, timeout=135)
    elif len(sys.argv) == 2:
        worker(sys.argv[1])
    else:
        raise SystemExit("run without arguments")

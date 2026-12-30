"""Exercise the instrumented fixture probe in private namespaces."""

import errno
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

from check import populate, probe, require, scan, usage

NAMES = ["d:" + "a" * 64, "d:" + "b" * 64]
FIRST = "Unknown:first Unknown:first held=2"
MATCH = "Matched Matched held=2"
ABORT = f"aborted{errno.EXDEV} held=0"


def interrupt(binary, root, action):
    with patch.dict(os.environ, MEMOPTIMA_BOUNDARY=action), probe(binary, root) as p:
        scan(p, 1, [], "held=0")
        baseline = usage(p)[0]
        scan(p, 2, NAMES, FIRST)
        ns = Path(f"/proc/{p.pid}/ns/{action}")
        if action != "enfile":
            before = ns.stat()
        scan(p, 3, NAMES, f"aborted{errno.ENFILE} held=0" if action == "enfile" else ABORT)
        require(usage(p)[0] == baseline, "descriptors left after abort")
        if action == "enfile":
            scan(p, 4, NAMES, FIRST)
            scan(p, 5, NAMES, MATCH)
        else:
            require(not os.path.samestat(before, ns.stat()), "namespace unchanged")
            scan(p, 4, NAMES, ABORT)
    print(action, "abort and cache checks passed")


def endpoints(binary, root, leaf):
    def restore():
        leaf.rename(root / "old")
        populate(leaf)
        leaf.rename(root / "other")
        (root / "old").rename(leaf)

    def bind():
        subprocess.run(["mount", "--bind", leaf, leaf], check=True)

    with patch.dict(os.environ, MEMOPTIMA_BOUNDARY="none"), probe(binary, root) as p:
        one = NAMES[:1]
        scan(p, 1, one, "Unknown:first held=1")
        scan(p, 2, one, "Matched held=1", pause=restore)
        try:
            scan(p, 3, one, ABORT, pause=bind)
        finally:
            subprocess.run(["umount", leaf], check=True)
        scan(p, 4, one, "Unknown:first held=1")
        scan(p, 5, one, "Matched held=1")
    print("restored path matched, bind mount aborted, recovery passed")


if __name__ == "__main__":
    binary = Path(sys.argv[1]).resolve(strict=True)
    if len(sys.argv) == 2:
        subprocess.run(["unshare", "--user", "--map-root-user", "--mount", "--propagation",
                        "private", "--cgroup", sys.executable, "-B", __file__, binary,
                        str(os.readlink("/proc/self/ns/mnt"))], check=True)
    elif len(sys.argv) == 3:
        require(os.readlink("/proc/self/ns/mnt") != sys.argv[2], "expected private mount namespace")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            parent = root / "fixture" / "docker"
            for name in NAMES:
                populate(parent / name[2:])
            for fault in ("enfile", "mnt", "cgroup"):
                interrupt(binary, root, fault)
            endpoints(binary, root, parent / NAMES[0][2:])
    else:
        raise SystemExit("expected instrumented probe path")

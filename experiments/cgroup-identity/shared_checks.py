"""Check shared slot contents and both candidates across two fixture sessions."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from check import deadline, populate, require
from scope_checks import FIRST, IDS, MATCH, run


def snapshot(proc):
    return {int(entry.name): os.readlink(entry) for entry in (proc / "fd").iterdir()}


def monitor(p, root, action, control):
    proc = Path("/proc") / str(p.pid)
    namespaces = [proc / "ns" / name for name in ("mnt", "cgroup")]
    original = [str(root / "fixture"), *map(os.readlink, namespaces)]
    leaves = sorted(str(root / "fixture" / "docker" / ident) for ident in IDS)
    counts = []

    def step(tag):
        with deadline(10):
            if counts:
                print("next", file=p.stdin, flush=True)
            row = p.stdout.readline().split()
        require(row and row[0] == tag, (action, tag, row))
        require(list(map(os.readlink, namespaces)) == original[1:], "namespace changed")
        descriptors = snapshot(proc)
        counts.append(len(descriptors))
        return row[1:], descriptors

    _, baseline = step("baseline")
    for start, end in ((1, 4), (5, 6)):
        fields, descriptors = step("scope")
        slots = list(map(int, fields))
        require(len(slots) == len(set(slots)) == 3 and not baseline.keys() & set(slots), fields)
        shared = dict(zip(slots, original))
        require(descriptors == baseline | shared, ("construction", descriptors))
        for seq in range(start, end + 1):
            if seq == 3 and action != "pass":
                previous = descriptors.copy()
                index, kind = action.split(":")
                if kind == "other":
                    slot = slots[int(index)]
                    shared[slot] = previous[slot] = str(root / "other")
                _, descriptors = step("replaced")
                require(descriptors == previous, ("replacement", action, descriptors))
            result, descriptors = step(str(seq))
            require(result == control[seq - start], (action, seq, result))
            fixed = baseline | shared
            require(fixed.items() <= descriptors.items(), ("shared slots", seq, descriptors))
            require(sorted(v for k, v in descriptors.items() if k not in fixed) == leaves,
                    ("leaf slots", seq, descriptors))
        _, descriptors = step("released")
        require(descriptors == baseline, ("cleanup", descriptors))
    print("next", file=p.stdin, flush=True)
    require(p.wait(timeout=10) == 0 and not p.stdout.read(), "driver failed")
    print(action, "fds", *counts)


def exercise(root, plain, driver):
    for ident in IDS:
        populate(root / "fixture" / "docker" / ident)
    (root / "other").mkdir()
    rows, _, _ = run(plain, root)
    control = [row for row, _ in rows[1:5]]
    require(control == [[FIRST, FIRST, "held=2"]] + [[MATCH, MATCH, "held=2"]] * 3, control)
    for action in ["pass"] + [f"{i}:{mode}" for i in range(3) for mode in ("same", "other")]:
        with subprocess.Popen([driver, action], cwd=root, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, text=True) as p:
            try:
                monitor(p, root, action, control)
            finally:
                if p.poll() is None:
                    p.kill()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plain", type=Path)
    parser.add_argument("driver", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp).resolve(), args.plain.resolve(strict=True), args.driver.resolve(strict=True))

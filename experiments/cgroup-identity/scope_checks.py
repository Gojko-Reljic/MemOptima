"""Check shared-scope invalidation and candidate-local recovery in the fixture probe."""

import argparse
import errno
import os
from pathlib import Path
import subprocess
import tempfile

from check import deadline, populate, require, usage

IDS = ["a" * 64, "b" * 64]
NAMES = ["d:" + ident for ident in IDS]
FIRST = "Unknown:first"
MATCH = "Matched"
ERROR = {"ino": errno.ENOTSUP, "mount": errno.ENOTSUP, "unsupported": errno.ENOTSUP,
         "denied": errno.EACCES, "lost": errno.EBADF}
MASK = {"ino": 0x100, "mount": 0x1000}  # STATX_INO, STATX_MNT_ID


def run(binary, root, fault="", denied=None):
    """Read a fresh process trace and count real descriptors after each response."""
    rows = []
    cuts = []
    trace = root / "trace"
    with trace.open("wb") as log, subprocess.Popen(
            [binary, "--fixture"], cwd=root, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=log, text=True, env=dict(os.environ, MEMOPTIMA_STATX_FAULT=fault)) as p:
        try:
            for seq in range(1, 7):
                if denied is not None and seq in (3, 4):
                    denied.chmod(0 if seq == 3 else 0o700)
                with deadline(10):
                    print("scan", seq, 32, 1, *(NAMES if 2 <= seq <= 5 else []),
                          file=p.stdin, flush=True)
                    response = p.stdout.readline().split()
                require(response and response[0].isdigit(), (fault, seq, response, trace.read_text()[-300:]))
                rows.append((response[1:], usage(p)[0]))
                cuts.append(len(trace.read_text().splitlines()))
            p.stdin.close()
            require(p.wait(timeout=10) == 0, "probe failed")
        finally:
            if p.poll() is None:
                p.kill()
    records = [line.split(" ", 5) for line in trace.read_text().splitlines()]
    require(rows[0][0] == ["held=0"] and rows[0] == rows[-1], "cleanup failed")
    for result, fds in rows:
        require(fds == rows[0][1] + int(result[-1].removeprefix("held=")), (fault, result, fds))
    return rows, records, cuts


def targets(root, records, cuts):
    """Locate both resolutions and the retained descriptor by path and order."""
    warm = records[cuts[0]:cuts[1]]
    batch = records[cuts[1]:cuts[2]]
    for index, ident in enumerate(IDS):
        leaf = str(root / "fixture" / "docker" / ident)
        calls = [r for r in batch if r[5] == leaf]
        prior = [r for r in warm if r[5] == leaf]
        require(len(calls) == 3 and len(prior) == 2, "unexpected leaf trace")
        require(calls[2][1] == prior[0][1] != calls[0][1], "wrong retained descriptor")
        for stage, record in zip(("read", "final", "prior"), calls):
            yield index, stage, record, False
        for label, path in (("root", str(root / "fixture")), ("mnt", "mnt:["),
                            ("cgroup", "cgroup:[")):
            shared = [r for r in batch if (r[5] == path if label == "root" else r[5].startswith(path))]
            require(len(shared) == 4, (label, shared))
            for phase in range(2):
                record = shared[2 * index + phase]
                require(int(record[0]) + {"root": 2, "mnt": 4, "cgroup": 3}[label]
                        == int(calls[phase][0]), "shared call order changed")
                yield index, label + ("-read", "-final")[phase], record, True


def check_trace(records, expected, action):
    hits = [r for r in records if r[2] != "pass"]
    require(len(hits) == 1, ("fault count", hits))
    hit = hits[0]
    require(hit[:2] == expected[:2] and hit[5] == expected[5] and hit[2] == action, hit)
    if action in MASK:
        require(int(hit[3]) == 0 and int(hit[4]) == int(expected[4]) & ~MASK[action], hit)
    else:
        require(int(hit[3]) == ERROR.get(action, 0), hit)


def exercise(root, plain, hooked):
    for ident in IDS:
        populate(root / "fixture" / "docker" / ident)
    control, _, _ = run(plain, root)
    rows, trace, cuts = run(hooked, root)
    require(rows == control, "instrumentation changed results or descriptor counts")
    require(rows[1][0] == [FIRST, FIRST, "held=2"], rows)
    require(all(row[0] == [MATCH, MATCH, "held=2"] for row in rows[2:5]), rows)
    print("baseline", rows[0][1], "control and pass-through agree")
    require(os.geteuid() != 0, "permission controls require an unprivileged user")
    fixture = root / "fixture"
    try:
        actual, _, _ = run(plain, root, denied=fixture)
    finally:
        fixture.chmod(0o700)
    require(actual[:2] == control[:2]
            and actual[2] == ([f"aborted{errno.EACCES}", "held=0"], control[0][1])
            and actual[3] == control[1] and actual[4:] == control[4:], actual)
    print("root chmod", *actual[2:5])
    for index, ident in enumerate(IDS):
        directory = root / "fixture" / "docker" / ident
        try:
            actual, _, _ = run(plain, root, denied=directory)
        finally:
            directory.chmod(0o700)
        failed = [MATCH, MATCH, "held=1"]
        failed[index] = f"Unknown:errno-{errno.EACCES}"
        recovery = [MATCH, MATCH, "held=2"]
        recovery[index] = FIRST
        require(actual[:2] == control[:2] and actual[2][0] == failed
                and actual[3][0] == recovery and actual[4:] == control[4:], actual)
        print("AB"[index], "chmod", *actual[2:5])
    count = shared = 0
    for index, stage, record, shared_scope in targets(root, trace, cuts):
        actions = ["ino", "mount", "denied", "unsupported"]
        if stage == "prior":
            actions += ["lost", "reuse", "reopen"]
        for action in actions:
            spec = record[0] + ":" + action
            actual, records, _ = run(hooked, root, spec)
            check_trace(records, record, action)
            expected = [(result.copy(), fds) for result, fds in control]
            if shared_scope:
                # Discard both the pending report and all predecessors, even
                # when A has already matched before the fault on B.
                expected[2] = ([f"aborted{ERROR[action]}", "held=0"], control[0][1])
                expected[3] = control[1]
                shared += 1
            elif action != "reopen":
                expected[2][0][index] = ("Unknown:metadata" if action == "reuse"
                                         else f"Unknown:errno-{ERROR[action]}")
                if action != "reuse":
                    expected[2][0][-1] = "held=1"
                    expected[2] = (expected[2][0], control[0][1] + 1)
                    expected[3][0][index] = FIRST
            require(actual == expected, (stage, action, actual, expected))
            count += 1
            print("AB"[index], stage, spec, *actual[2:5])
    require((count, shared) == (78, 48), (count, shared))
    print(count, "cases passed including", shared, "shared-scope aborts")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plain", type=Path)
    parser.add_argument("hooked", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp).resolve(), args.plain.resolve(strict=True), args.hooked.resolve(strict=True))

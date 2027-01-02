"""Check ordinary descriptor reuse after fixture eviction and batch abort."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from check import require, scan
from current_checks import METRICS, marker
from scope_checks import FIRST, IDS, MATCH, NAMES
from shared_checks import snapshot

# Scan 4 only: requested leaves, capacity, eligible predecessors, retained leaves.
CASES = {
    "control": ("ab", 2, "ab", "ab"),
    "omit-a": ("b", 2, "b", "b"),
    "omit-b": ("a", 2, "a", "a"),
    "cap-one": ("ab", 1, "a", "a"),
    "cap-zero": ("ab", 0, "", ""),
    "abort": ("ab", 2, "ab", ""),
}


def verify_trace(events, previous, eligible, names, actual, abort):
    """Match leaf lifetimes to independent /proc snapshots at both boundaries."""
    rows = iter(events)
    dropped = [["close", previous[x], x] for x in previous if x not in eligible]
    require(sorted(next(rows, []) for _ in dropped) == sorted(dropped), "eviction closes")
    pending = {}
    for leaf in names:
        first = next(rows, [])
        require(len(first) == 3 and first[0] == "key" and first[2] == leaf, first)
        slot = first[1]
        pending[leaf] = slot
        for metric in [*METRICS, METRICS[0]]:
            expected = ["read", slot, leaf, metric, str(marker(leaf, metric))]
            require(next(rows, []) == expected, expected)
        final = next(rows, [])
        require(len(final) == 3 and final[0] == "key" and final[2] == leaf
                and final[1] != slot, final)
        require(next(rows, []) == ["close", final[1], leaf], "final descriptor")
        if leaf in eligible:
            old = previous[leaf]
            require(old != slot and next(rows, []) == ["key", old, leaf], "prior query")
            require(next(rows, []) == ["close", old, leaf], "prior close")
        if leaf in actual:
            require(slot == actual[leaf], "wrong retained slot")
        elif not abort:
            require(next(rows, []) == ["close", slot, leaf], "uncached close")
            del pending[leaf]
    remaining = [["close", fd, x] for x, fd in pending.items() if x not in actual]
    require(sorted(rows) == sorted(remaining), "pending closes")


def exercise(binary, root, case, hooked):
    proc_trace = root / "trace"
    history = []
    counts = []
    with proc_trace.open("wb") as log, subprocess.Popen(
            [binary, "--fixture"], cwd=root, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=log, text=True, env=dict(os.environ, MEMOPTIMA_STATX_FAULT="")) as p:
        try:
            offset = 0
            previous = {}
            for seq in range(1, 8):
                names, cap, eligible, held = "ab", 2, previous, "ab"
                if seq in (1, 7):
                    names = eligible = held = ""
                if seq == 4:
                    names, cap, eligible, held = CASES[case]
                abort = seq == 4 and case == "abort"
                verdicts = ["aborted"] if abort else [MATCH if x in eligible else FIRST for x in names]
                expected = " ".join([*verdicts, f"held={len(held)}"])
                scan(p, seq, [NAMES["ab".index(x)] for x in names], expected, cap, abort=abort)
                table = snapshot(Path("/proc") / str(p.pid))
                if seq == 1:
                    base = table
                require(base.items() <= table.items() and len(table) == len(base) + len(held),
                        (seq, table))
                extra = {path: str(fd) for fd, path in table.items() if fd not in base}
                actual = {x: extra[str(root / "fixture" / "docker" / (x * 64))] for x in held}
                if hooked:
                    lines = proc_trace.read_text().splitlines()
                    verify_trace([line.split() for line in lines[offset:]], previous, eligible,
                                 names, actual, abort)
                    offset = len(lines)
                counts.append(len(table))
                history.append(actual)
                previous = actual
            p.stdin.close()
            require(p.wait(timeout=10) == 0 and not p.stdout.read(), "probe failed")
            require(len(proc_trace.read_text().splitlines()) == offset, "unexpected diagnostics")
        finally:
            if p.poll() is None:
                p.kill()
    return counts, history


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plain", type=Path)
    parser.add_argument("hooked", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        for ident in IDS:
            folder = root / "fixture" / "docker" / ident
            folder.mkdir(parents=True)
            for name in METRICS:
                (folder / name).write_bytes(bytes([marker(ident[0], name), 10]))
        for case in CASES:
            counts, history = exercise(args.plain.resolve(strict=True), root, case, False)
            traced, slots = exercise(args.hooked.resolve(strict=True), root, case, True)
            require(counts == traced, "instrumentation changed descriptor counts")
            print(case, counts, "plain", history[2:5], "traced", slots[2:5])


if __name__ == "__main__":
    main()

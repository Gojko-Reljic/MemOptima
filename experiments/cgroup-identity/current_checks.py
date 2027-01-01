"""Verify active descriptor substitution against actual fixture paths and bytes."""

import argparse
from pathlib import Path
import tempfile

from check import require
from scope_checks import FIRST, IDS, MATCH, run

FILES = """current min low high max peak events events.local stat swap.current swap.high
           swap.max swap.peak swap.events pressure""".split()
METRICS = ["memory." + name for name in FILES]


def marker(source, name):
    return 33 + "abx".index(source) * len(METRICS) + METRICS.index(name)


def verify(records, cuts, action):
    prior = {}
    start = 0
    for seq, stop in enumerate(cuts, 1):
        events = iter(records[start:stop])
        start = stop
        if 2 <= seq <= 5:
            for leaf in "ab":
                before = seq == 3 and action == leaf + ":before"
                after = seq == 3 and action == leaf + ":after"
                first = next(events, [])
                require(len(first) == 3 and first[0] == "key" and first[2] == leaf, (seq, first))
                slot = first[1]
                require(int(slot) >= 3 and slot not in [p[0] for p in prior.values()], first)
                if before:
                    require(next(events, []) == ["swap", slot, leaf], "missing early swap")
                source = "x" if before else leaf
                for name in [*METRICS, METRICS[0]]:
                    row = next(events, [])
                    expected = ["read", slot, source, name, str(marker(source, name))]
                    require(row == expected, (seq, row, expected))
                if after:
                    require(next(events, []) == ["swap", slot, leaf], "missing late swap")
                final = next(events, [])
                require(len(final) == 3 and final[0] == "key" and final[2] == leaf
                        and final[1] != slot, (seq, final))
                require(next(events, []) == ["close", final[1], leaf], "final close")
                if leaf in prior:
                    require(next(events, []) == ["key", *prior[leaf]], (seq, leaf, prior))
                    require(next(events, []) == ["close", *prior[leaf]], "prior close")
                prior[leaf] = (slot, "x" if before or after else leaf)
        if seq == 6:
            require(sorted(events) == sorted(["close", *item] for item in prior.values()),
                    "retained leaf cleanup")
        require(not list(events), ("extra events", seq))
    require(len(cuts) == 6 and start == len(records), "incomplete trace")


def exercise(root, plain, hooked):
    for source, folder in zip("abx", [root / "fixture" / "docker" / ident for ident in IDS]
                              + [root / "other"]):
        folder.mkdir(parents=True)
        for name in METRICS:
            (folder / name).write_bytes(bytes([marker(source, name), 10]))
    control, _, _ = run(plain, root)
    require(control[1][0] == [FIRST, FIRST, "held=2"] and
            all(row[0] == [MATCH, MATCH, "held=2"] for row in control[2:5]), control)
    for action in ("", "a:before", "b:before", "a:after", "b:after"):
        rows, records, cuts = run(hooked, root, action)
        verify(records, cuts, action)
        expected = list(control)
        if action:
            recovery = [MATCH, MATCH, "held=2"]
            recovery["ab".index(action[0])] = "Unknown:metadata"
            expected[3] = (recovery, control[3][1])
        require(rows == expected, (action, rows))
        print(action or "pass", *rows[2][0], *rows[3][0], "fds", *(n for _, n in rows))
        for record in records:
            print(*record)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plain", type=Path)
    parser.add_argument("hooked", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp).resolve(), args.plain.resolve(strict=True), args.hooked.resolve(strict=True))

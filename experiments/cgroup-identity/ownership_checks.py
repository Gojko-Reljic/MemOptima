"""Check the leaf lifetime trace independently of the probe's fixture verdicts."""

import argparse
from pathlib import Path
import tempfile

from check import populate, require
from scope_checks import FIRST, IDS, MATCH, run


def verify(records, cuts, action):
    live = {}
    anchors = {}
    serial = 0
    events = iter(records)

    def take(name, *fields):
        row = next(events, None)
        require(row == [name, *map(str, fields)], (action, name, fields, row))

    def acquire(leaf):
        nonlocal serial
        serial += 1
        row = next(events, None)
        require(row and len(row) == 4 and row[0] == "open" and
                row[2:] == [str(serial), leaf], (action, serial, row))
        fd = int(row[1])
        require(fd >= 3 and fd not in live, (row, live))
        live[fd] = (serial, leaf)
        return fd

    def close(fd):
        take("close", fd, *live.pop(fd))

    offset = 0
    for seq, stop in enumerate(cuts, 1):
        events = iter(records[offset:stop])
        offset = stop
        if seq == 3 and action:
            leaf, kind = action.split(":")
            dest = anchors[leaf]
            source = acquire(leaf if kind == "same" else "x")
            take("displaced", dest, *live[dest])
            live[dest] = live[source]
            take("installed", dest, *live[dest])
            close(source)
        take("begin", seq)
        if seq == 6:
            for fd in anchors.values():
                close(fd)
            anchors.clear()
        elif seq >= 2:
            for leaf in "ab":
                current = acquire(leaf)
                take("key", current, *live[current])
                final = acquire(leaf)
                take("key", final, *live[final])
                close(final)
                if leaf in anchors:
                    prior = anchors[leaf]
                    take("key", prior, *live[prior])
                    close(prior)
                anchors[leaf] = current
        take("end", seq)
        require(list(events) == [] and set(live) == set(anchors.values()), (seq, live))
    require(len(cuts) == 6 and offset == len(records) and not live, (cuts, live))


def exercise(root, plain, hooked):
    for ident in IDS:
        populate(root / "fixture" / "docker" / ident)
    (root / "other").mkdir()
    control, _, _ = run(plain, root)
    require(control[1][0] == [FIRST, FIRST, "held=2"] and
            all(row[0] == [MATCH, MATCH, "held=2"] for row in control[2:5]), control)
    for action in ("", "a:same", "a:other", "b:same", "b:other"):
        rows, records, cuts = run(hooked, root, action)
        verify(records, cuts, action)
        expected = list(control)
        if action.endswith(":other"):
            result = [MATCH, MATCH, "held=2"]
            result["ab".index(action[0])] = "Unknown:metadata"
            expected[2] = (result, control[2][1])
        require(rows == expected, (action, rows))
        print(action or "pass", *rows[2][0], "fds", *(n for _, n in rows))
        for record in records:
            print(*record)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plain", type=Path)
    parser.add_argument("hooked", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp).resolve(), args.plain.resolve(strict=True), args.hooked.resolve(strict=True))

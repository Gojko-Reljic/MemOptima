"""Compare release and overlap traces from the standalone recreation fixture."""

import argparse
from pathlib import Path
import subprocess
import tempfile

from check import require


def verify(lines, retain, rounds=256):
    events = iter(lines)

    def event(tag, size):
        fields = next(events, "").split()
        require(len(fields) == size + 1 and fields[0] == tag, (tag, fields))
        return tuple(map(int, fields[1:]))

    baseline, = event("baseline", 1)
    require(baseline >= 4, baseline)
    previous = None
    seen = set()
    adjacent = older = slots = 0
    for index in range(rounds):
        prior = event("prior", 4)
        before = prior[1:]
        require(previous is None or previous == before, ("between rounds", previous, before))
        if not retain:
            event("released", 0)
        event("absent", 0)
        current = event("current", 4)
        after = current[1:]
        require(prior[0] >= 3 and current[0] >= 3 and before[:2] == after[:2], (prior, current))
        if retain:
            require(event("rechecked", 4) == prior and current[0] != prior[0], "invalid overlap")
            event("released", 0)
        require(event("end", 1) == (index,), index)
        slots += prior[0] == current[0]
        if before == after:
            require(not retain, ("equal keys under overlap", index, prior, current))
            adjacent += 1
        elif after in seen:
            older += 1
        seen.add(before)
        previous = after
    require(next(events, None) is None, "unexpected trailing trace")
    return baseline, slots, adjacent, older


def exercise(binary, parent):
    for mode in ("release", "retain"):
        with tempfile.TemporaryDirectory(dir=parent) as tmp:
            result = subprocess.run([binary, mode], cwd=tmp, text=True, stdout=subprocess.PIPE,
                                    check=True, timeout=60)
            counts = verify(result.stdout.splitlines(), mode == "retain")
            require(not list((Path(tmp) / "trial").iterdir()), "unexpected fixture residue")
            print(mode, "rounds=256 baseline={} slot_reuse={} adjacent={} older={}".format(*counts))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("parent", type=Path)
    args = parser.parse_args()
    exercise(args.binary.resolve(strict=True), args.parent.resolve(strict=True))

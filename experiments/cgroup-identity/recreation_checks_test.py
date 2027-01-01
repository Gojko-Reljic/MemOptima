"""Synthetic traces exercise classifications a filesystem need never produce."""

import unittest

from recreation_checks import verify


def trace(inodes, retain):
    lines = ["baseline 4"]
    for index, (old, new) in enumerate(zip(inodes, inodes[1:])):
        lines.append(f"prior 4 10 20 {old}")
        if not retain:
            lines.append("released")
        lines.extend(["absent", f"current {5 if retain else 4} 10 20 {new}"])
        if retain:
            lines.extend([f"rechecked 4 10 20 {old}", "released"])
        lines.append(f"end {index}")
    return lines


class RecreationChecks(unittest.TestCase):
    def test_release_allows_immediate_reuse(self):
        self.assertEqual(verify(trace([1, 1], False), False, 1), (4, 1, 1, 0))

    def test_equal_keys_during_overlap_fail(self):
        with self.assertRaisesRegex(RuntimeError, "equal keys under overlap"):
            verify(trace([1, 1], True), True, 1)

    def test_older_reuse_is_separate(self):
        self.assertEqual(verify(trace([1, 2, 1], True), True, 2), (4, 0, 0, 1))

    def test_wrong_release_order_fails(self):
        with self.assertRaises(RuntimeError):
            verify(trace([1, 2], False), True, 1)

    def test_unstable_prior_fails(self):
        rows = trace([1, 2], True)
        rows[4] = "rechecked 4 10 20 3"
        with self.assertRaisesRegex(RuntimeError, "invalid overlap"):
            verify(rows, True, 1)


if __name__ == "__main__":
    unittest.main()

"""Offline checks for the Fedora control runner. No Docker access required."""

import struct
import unittest
from unittest.mock import patch

import fedora_controls as controls


def note(name, data, kind=3):
    header = struct.pack("=III", len(name), len(data), kind)
    return header + name + bytes(-len(name) % 4) + data + bytes(-len(data) % 4)


class BuildIdTest(unittest.TestCase):
    def test_alignment_and_selection(self):
        blob = note(b"Linux", b"x") + note(b"GNU\0", b"xx", 1) + note(b"GNU\0", b"abc")
        self.assertEqual(controls.running_id(blob), "616263")

    def test_invalid_notes(self):
        valid = note(b"GNU\0", bytes.fromhex(controls.BUILD_ID))
        for blob in (b"", valid * 2, valid[:-1], valid + b"x"):
            with self.subTest(length=len(blob)), self.assertRaises(RuntimeError):
                controls.running_id(blob)

    @patch.object(controls, "docker")
    def test_wrong_running_build_stops_before_docker(self, docker):
        with patch.object(controls.os, "uname") as uname, \
                patch.object(controls.Path, "read_bytes", return_value=note(b"GNU\0", b"bad")):
            uname.return_value.release = controls.RELEASE
            with self.assertRaisesRegex(RuntimeError, "running build mismatch"):
                controls.verify_host()
        docker.assert_not_called()


if __name__ == "__main__":
    unittest.main()

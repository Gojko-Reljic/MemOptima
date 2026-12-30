"""Regression controls for the manual Linux probe controller."""

import contextlib
import io
import signal
import subprocess
import sys
import unittest
from unittest.mock import patch

import check


class ControllerTest(unittest.TestCase):
    def test_deadline_reaps_stalled_probe(self):
        for stage, setup in (
            ("barrier", "input()"),
            ("partial response", "input(); print('123', end='', flush=True)"),
            ("after resume", "input(); print('ready', flush=True); input()"),
            ("blocked write", "pass"),
        ):
            with self.subTest(stage=stage):
                command = [sys.executable, "-c", f"import time; {setup}; time.sleep(4)"]
                child = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                         text=True)
                previous = signal.getsignal(signal.SIGALRM)
                pause = (lambda: None) if stage in ("barrier", "after resume") else None
                names = ["x" * 2048] * 4096 if stage == "blocked write" else ["x"]
                with patch.object(check.subprocess, "Popen", return_value=child):
                    with self.assertRaises(TimeoutError), check.probe("unused") as process:
                        check.scan(process, 1, names, "", pause=pause, timeout=0.25)
                self.assertEqual(child.poll(), -signal.SIGKILL)
                self.assertEqual(signal.getsignal(signal.SIGALRM), previous)
                self.assertEqual(signal.getitimer(signal.ITIMER_REAL)[0], 0)

    def test_root_reports_skip(self):
        output = io.StringIO()
        with patch.object(check.os, "geteuid", return_value=0), contextlib.redirect_stderr(output):
            check.access_control(None, None, None)
        self.assertIn("SKIP", output.getvalue())
        self.assertIn("EACCES", output.getvalue())


if __name__ == "__main__":
    unittest.main()

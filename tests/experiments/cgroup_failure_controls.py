"""Non-root local filesystem controls for ADR-098. No Docker access required."""

import errno
import os
from pathlib import Path
import resource
import tempfile

from cgroup_instance import FLAGS, check, key, read_current


def expect_open_error(directory, expected):
    try:
        fd = os.open(directory, FLAGS)
    except OSError as error:
        check(error.errno == expected, str(error))
        print(errno.errorcode[expected])
    else:
        os.close(fd)
        raise RuntimeError("Unexpected successful open")


def exhaust(directory):
    soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
    held = []
    try:
        resource.setrlimit(resource.RLIMIT_NOFILE, (32, hard))
        while len(held) < 32:
            try:
                held.append(os.open(directory, FLAGS))
            except OSError as error:
                if error.errno != errno.EMFILE:
                    raise
                break
        expect_open_error(directory, errno.EMFILE)
    finally:
        for fd in held:
            os.close(fd)
        resource.setrlimit(resource.RLIMIT_NOFILE, (soft, hard))


def controls(parent):
    directory = parent / "scope"
    saved = parent / "original"
    expect_open_error(directory, errno.ENOENT)
    directory.mkdir()
    parent.chmod(0)
    try:
        expect_open_error(directory, errno.EACCES)
    finally:
        parent.chmod(0o700)
    exhaust(directory)
    (directory / "memory.current").write_text("1")
    held = os.open(directory, FLAGS)
    try:
        initial = key(os.fstat(held))
        directory.rename(saved)
        directory.mkdir()
        (directory / "memory.current").write_text("2")
        check(key(directory.stat()) != initial, "Expected replacement")
        check(read_current(held) == 1, "Original handle lost its binding")
        check(int((directory / "memory.current").read_text()) == 2, "Expected rebound path")
        directory.rename(parent / "replacement")
        saved.rename(directory)
        check(key(directory.stat()) == initial, "Expected original key")
        print("A-B-A path changes can escape endpoint comparison")
    finally:
        os.close(held)


if __name__ == "__main__":
    check(os.geteuid() != 0, "Run as an unprivileged user")
    with tempfile.TemporaryDirectory() as root:
        controls(Path(root))

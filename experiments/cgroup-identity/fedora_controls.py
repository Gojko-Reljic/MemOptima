"""Opt-in ADR-101 live controls for the audited Fedora kernel."""

import argparse
from contextlib import contextmanager
import errno
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

from check import ROOT, probe, require, scan, usage

sys.path.insert(0, str(ROOT / "tests" / "experiments"))
from cgroup_instance import container, docker, key, path, read_current, snapshot

RELEASE = "7.3.11-200.fc44.x86_64"
BUILD_ID = "75be87450e5360c6bd872c6ce335b466ca83f591"
IMAGE = "sha256:f59abe656b692d901e184be3445e084786602108599d2a51d229c0f5a48c71bf"
FIRST = "Unknown:first held=1"
EQUAL = "Unknown:equal held=1"


def running_id(notes):
    offset = 0
    ids = []
    while offset < len(notes):
        require(len(notes) - offset >= 12, "truncated note header")
        namesz, size, kind = struct.unpack_from("=III", notes, offset)
        offset += 12
        desc = offset + ((namesz + 3) & ~3)
        end = desc + ((size + 3) & ~3)
        require(end <= len(notes), "truncated note body")
        if kind == 3 and notes[offset:offset + namesz] == b"GNU\0":
            ids.append(notes[desc:desc + size].hex())
        offset = end
    require(len(ids) == 1, "expected one GNU build ID")
    return ids[0]


def verify_host():
    require(os.uname().release == RELEASE, "unexpected kernel release")
    active = running_id(Path("/sys/kernel/notes").read_bytes())
    require(active == BUILD_ID, "running build mismatch")
    with tempfile.TemporaryDirectory() as tmp:
        elf = Path(tmp) / "vmlinux"
        with elf.open("wb") as out:
            subprocess.run(["bash", f"/usr/src/kernels/{RELEASE}/scripts/extract-vmlinux",
                            f"/boot/vmlinuz-{RELEASE}"], stdout=out, check=True, timeout=60)
        notes = subprocess.check_output(["readelf", "-n", elf], text=True,
                                        env=dict(os.environ, LC_ALL="C"), timeout=30)
        require([line.split()[-1] for line in notes.splitlines() if "Build ID:" in line]
                == [BUILD_ID], "installed build mismatch")
    require(docker("info", "-f", "{{.KernelVersion}} {{.CgroupVersion}} {{.CgroupDriver}}")
            == f"{RELEASE} 2 systemd", "expected local systemd cgroup v2 host")
    require(docker("image", "inspect", "-f", "{{.Id}}", IMAGE) == IMAGE, "missing local image")
    print("verified", RELEASE, active, "Docker", docker("version", "-f", "{{.Server.Version}}"))


@contextmanager
def anchor(cid):
    fd = os.open(path(cid), os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        require(os.fstat(fd).st_nlink > 0, "unlinked at open")
        read_current(fd)
        yield fd
    finally:
        os.close(fd)


def wait_absent(directory):
    deadline = time.monotonic() + 10
    while True:
        try:
            directory.lstat()
        except FileNotFoundError:
            return
        require(time.monotonic() < deadline, "scope still present after stop")
        time.sleep(0.05)


def replace(cid, separate=False):
    before = snapshot(cid)[0]
    with anchor(cid) as old:
        original = key(os.fstat(old))
        if separate:
            docker("stop", "-t", "0", cid)
            wait_absent(path(cid))
            docker("start", cid)
        else:
            docker("restart", "-t", "0", cid)
        require(snapshot(cid)[0] != before, "execution unchanged")
        with anchor(cid) as new:
            detached = os.fstat(old)
            require(detached.st_nlink == 0, "old directory still linked")
            try:
                read_current(old)
            except FileNotFoundError:
                pass
            else:
                raise RuntimeError("detached directory still serves memory.current")
            require(key(detached) == original, "retained key mutated")
            require(key(os.fstat(new)) != original, "possible collision under overlap")
    print("stop/start" if separate else "restart", "detached, new scope, distinct keys")


def live(binary, cid):
    names = ["s:" + cid]
    with probe(binary) as p:
        scan(p, 1, [], "held=0")
        baseline = usage(p)[0]
        with anchor(cid) as stable:
            before, worker, *_ = snapshot(cid)
            scan(p, 2, names, FIRST)
            scan(p, 3, names, EQUAL)
            docker("exec", cid, "sh", "-c",
                   'old=$(cat /dev/shm/worker); kill "$old"; '
                   'while [ "$(cat /dev/shm/worker)" = "$old" ]; do sleep 0.02; done')
            after, current, *_ = snapshot(cid)
            require(before == after and current != worker, "worker control failed")
            require(os.path.samestat(os.fstat(stable), path(cid).stat()), "stable key changed")
            scan(p, 4, names, EQUAL)
        print("stable and worker replacement", EQUAL)
        for seq in range(5, 15):
            replace(cid, separate=seq >= 10)
            scan(p, seq, names, "Changed held=1")
        print("10 between-scan changes confirmed")
        scan(p, 15, names, f"Unknown:errno-{errno.ESTALE} held=0", pause=lambda: replace(cid))
        require(usage(p)[0] == baseline, "anchor leaked after failed revalidation")
        scan(p, 16, names, FIRST)
        scan(p, 17, names, EQUAL)
        scan(p, 18, names, "Unknown:first held=0", cap=0)
        require(usage(p)[0] == baseline, "anchor survived eviction")
        replace(cid)
        scan(p, 19, names, FIRST)
        scan(p, 20, names, EQUAL)
        scan(p, 21, [], "held=0")
        require(usage(p)[0] == baseline, "anchor leaked after removal")
        print("revalidation, eviction and recovery passed, baseline FDs", baseline)


def switch_context(binary, cid, kind):
    names = ["s:" + cid]
    cmd = ["unshare", "--user", "--map-root-user", "--mount", "--propagation",
           "private", "--cgroup", binary, "--live"]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                          env=dict(os.environ, MEMOPTIMA_BOUNDARY=kind)) as p:
        try:
            scan(p, 1, [], "held=0")
            baseline = usage(p)[0]
            ns = Path(f"/proc/{p.pid}/ns/{kind}")
            before = ns.stat()
            scan(p, 2, names, FIRST)
            scan(p, 3, names, EQUAL)
            scan(p, 4, names, EQUAL)
            for seq in (5, 6):
                scan(p, seq, names, f"aborted{errno.EXDEV} held=0")
                require(usage(p)[0] == baseline, "anchor leaked after abort")
                require(not os.path.samestat(before, ns.stat()), "namespace unchanged")
            p.stdin.close()
            require(p.wait(timeout=10) == 0, "probe failed")
        finally:
            if p.poll() is None:
                p.kill()
    print(kind, "switch and retry aborted, baseline FDs", baseline)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    parser.add_argument("instrumented", type=Path)
    args = parser.parse_args()
    normal = args.probe.resolve(strict=True)
    instrumented = args.instrumented.resolve(strict=True)
    verify_host()
    with container(IMAGE) as cid:
        print("temporary container", cid[:12])
        for kind in ("mnt", "cgroup"):
            switch_context(instrumented, cid, kind)
        live(normal, cid)
    print("container removed")

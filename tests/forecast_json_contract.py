"""Offline ADR-095 checks. Run with Python 3 and jsonschema 4.23.0, passing the CLI path."""

import copy
import json
import math
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
from importlib.metadata import version

from jsonschema import Draft202012Validator, ValidationError


FIXTURES = Path(__file__).resolve().parent / "fixtures"
SCHEMA = FIXTURES.parents[1] / "docs/schemas/reports/evidence_forecast/v1.schema.json"
DURATION = "estimated_time_to_memory_max_ms"
GROWTH = "growth_bytes_per_second"
GOLDEN = (FIXTURES / "forecast_json_available.json").read_bytes()


def unique_object(pairs):
    if len(dict(pairs)) != len(pairs):
        raise ValueError("duplicate key")
    return dict(pairs)


def validate(raw, validator):
    assert raw.isascii() and raw.endswith(b"\n") and raw.count(b"\n") == 1
    doc = json.loads(raw, object_pairs_hook=unique_object, parse_constant=reject_constant)
    validator.validate(doc)
    assert list(doc) == ["report_kind", "report_version", "application_version", "data"]
    assert type(doc["report_version"]) is int
    data = doc["data"]
    assert list(data) == ["artifact_path", "incomplete", "sample_count", "containers"]
    path = data["artifact_path"]
    assert list(path) == ["encoding", "value"]
    if path["encoding"] == "hex":
        original = bytes.fromhex(path["value"])
        try:
            original.decode("utf8")
        except UnicodeDecodeError:
            pass
        else:
            raise ValueError("unnecessary hex")
    else:
        original = path["value"].encode("utf8")
    assert 0 < len(original) <= 4095 and b"\0" not in original
    samples = data["sample_count"]
    assert type(samples) is int
    previous = ""
    for row in data["containers"]:
        assert list(row) == ["container_id", "observed_sample_count", "status", GROWTH, DURATION]
        assert previous < row["container_id"]
        previous = row["container_id"]
        count = row["observed_sample_count"]
        assert type(count) is int and count <= samples
        assert (count < samples) == (row["status"] == "unavailable_container_not_observed_continuously")
        if row["status"] == "available":
            assert math.isfinite(row[GROWTH]) and int(row[DURATION]) <= 2**63 - 1
    return data


def reject_constant(token):
    raise ValueError(token)


def malformed_documents():
    yield GOLDEN.replace(b'"report_version":1', b'"report_version":1.0')
    yield GOLDEN.replace(b'"report_version":1', b'"report_version":1,"report_version":1')
    yield GOLDEN.replace(b':20,', b':NaN,')
    yield GOLDEN.replace(b':20,', b':1e999,')
    for field in ("report_kind", "data", "artifact_path", "containers"):
        doc = json.loads(GOLDEN)
        target = doc if field in doc else doc["data"]
        del target[field]
        yield encode(doc)
    for key, value in [(DURATION, x) for x in ("9223372036854775808", "01", "-1", 1, None)] + [
        (GROWTH, 0), (GROWTH, -1), ("extra", True), ("status", "unknown"),
        ("container_id", "A"*64), ("observed_sample_count", 0), ("observed_sample_count", 4)
    ]:
        doc = json.loads(GOLDEN)
        doc["data"]["containers"][0][key] = value
        yield encode(doc)
    for tag, value in [("hex", "66"), ("hex", "f"), ("hex", "ff00"),
                       ("utf8", "\0"), ("utf8", "é"*2048), ("utf8", "\ud800")]:
        doc = json.loads(GOLDEN)
        doc["data"]["artifact_path"] = {"encoding": tag, "value": value}
        yield encode(doc)
    for digit in "a0":
        doc = json.loads(GOLDEN)
        rows = doc["data"]["containers"]
        rows.append(dict(rows[0], container_id=digit*64))
        yield encode(doc)
    doc = json.loads(GOLDEN)
    doc["data"]["sample_count"] = 4
    yield encode(doc)


def encode(value):
    return json.dumps(value, separators=(",", ":")).encode() + b"\n"


def check_cli(exe, directory, validator):
    app = subprocess.check_output([exe, "--version"]).split()[1]
    command = [exe, "forecast", "evidence"]
    source = directory / "f"

    def run(records, path=b"f", failure=False):
        (directory / os.fsdecode(path)).write_bytes(b"".join(map(encode, records)))
        proc = subprocess.run([*command, path, "--format", "json"], cwd=directory,
                              capture_output=True, timeout=30)
        if failure:
            text = subprocess.run([*command, path], cwd=directory, capture_output=True, timeout=30)
            assert proc.returncode == text.returncode == 1 and not proc.stdout
            assert proc.stderr == text.stderr and proc.stderr.startswith(b"Error:")
            return
        assert proc.returncode == 0 and not proc.stderr, proc.stderr
        return validate(proc.stdout, validator), proc.stdout

    def golden(name):
        return (FIXTURES / f"forecast_json_{name}.json").read_bytes().replace(b"0.14.0", app)

    def fixture(name):
        return list(map(json.loads, (FIXTURES / f"forecast_{name}.jsonl").read_bytes().splitlines()))

    for name in ("v1", "v2"):
        records = fixture(name)
        assert run(records)[1] == golden("available")
        records[2]["containers"] = []
        assert run(records)[1] == golden("discontinuous")
        assert run(records[:1], b"\xff")[1] == golden("start")
    data, _ = run(fixture("v2_not_exposed"))
    assert [r["status"] for r in data["containers"]] == [
        "unavailable_current_memory", "unavailable_memory_max"]
    records = fixture("v1")
    for path in (b"--format", b".//f ", b"f\n", b"a\xff"):
        data, _ = run(records, path)
        assert data["artifact_path"]["value"] == (path.hex() if b"\xff" in path else path.decode())
    assert subprocess.check_output([*command, "--format"], cwd=directory).startswith(b"Evidence forecast")
    for args in [["evidence", "--format", "json"], ["evaluate", "missing", "--format", "json"],
                 ["evidence", "f", "--format", "json", "--format", "json"]]:
        proc = subprocess.run([exe, "forecast", *args], cwd=directory, capture_output=True)
        assert proc.returncode == 2 and not proc.stdout

    empty = copy.deepcopy(records)
    for sample in empty[1:4]:
        sample["containers"] = []
    assert run(empty)[0]["containers"] == []
    failed = dict(records[-1], outcome="failed", completed_sample_count=0,
                  failure={"code": "output_write_failed", "detail": "write failed"})
    assert not run([records[0], failed])[0]["incomplete"]
    for i, sample in enumerate(records[1:4]):
        row = sample["containers"][0]
        row["cgroup_path"] = f"/docker/{i}"
        row["memory"].update(current_bytes=str(i*10000), max_bytes="20001")
    data, _ = run(records[:-1])
    assert data["incomplete"] and len(data["containers"]) == 1
    assert data["containers"][0][GROWTH] == 2000 and data["containers"][0][DURATION] == "0"
    records[3]["containers"].append(copy.deepcopy(records[3]["containers"][0]))
    assert run(records)[0]["containers"][0]["observed_sample_count"] == 3
    records[3]["containers"][1]["memory"]["current_bytes"] = "1"
    run(records, failure=True)
    records = fixture("v2")
    records[2]["containers"][0]["memory"]["max_bytes"] = "max"
    assert run(records)[0]["containers"][0]["status"] == "not_applicable_unlimited_memory_max"
    records = fixture("v2")
    records[2]["captured_at_utc"] = records[1]["captured_at_utc"]
    assert run(records)[0]["containers"][0]["status"] == "unavailable_non_increasing_timestamps"
    records[2]["captured_at_utc"] = "bad"
    run(records, failure=True)

    records = fixture("v1")
    for i, sample in enumerate(records[1:4]):
        row = sample["containers"][0]
        sample["containers"] = [dict(row, container_id=f"{j:064x}") for j in range(i, 4097, 3)]
    data, _ = run(records)
    assert len(data["containers"]) == 4097
    assert source.exists()
    args = [*command, source, "--format", "json"]
    error = b"Error: unable to write JSON report to standard output.\n"
    with open("/dev/full", "wb") as full:
        proc = subprocess.run(args, stdout=full, stderr=subprocess.PIPE)
        assert proc.returncode == 1 and proc.stderr == error
    for default in (True, False):
        read_fd, write_fd = os.pipe()
        os.close(read_fd)
        with os.fdopen(write_fd, "wb") as pipe:
            proc = subprocess.run(args, stdout=pipe, stderr=subprocess.PIPE, restore_signals=default)
        if default:
            assert proc.returncode == -signal.SIGPIPE
        else:
            assert proc.returncode == 1 and proc.stderr == error


if __name__ == "__main__":
    if not __debug__ or version("jsonschema") != "4.23.0":
        raise RuntimeError("Use jsonschema 4.23.0 with Python assertions enabled")
    schema = json.loads(SCHEMA.read_bytes())
    Draft202012Validator.check_schema(schema)
    validator = Draft202012Validator(schema)
    for path in FIXTURES.glob("forecast_json_*.json"):
        validate(path.read_bytes(), validator)
    for raw in malformed_documents():
        try:
            validate(raw, validator)
        except (AssertionError, ValueError, ValidationError):
            continue
        raise AssertionError(raw)
    with tempfile.TemporaryDirectory() as tmp:
        check_cli(Path(sys.argv[1]).resolve(), Path(tmp), validator)
    print("ADR-095 offline checks passed")

"""Offline ADR-096 checks. Pass the CLI executable as the only argument."""

import json
import os
import re
import signal
import subprocess
import sys
import tempfile
from importlib.metadata import version
from pathlib import Path

from jsonschema import Draft202012Validator, ValidationError


FIXTURES = Path(__file__).resolve().parent / "fixtures"
SCHEMA = FIXTURES.parents[1] / "docs/schemas/reports/evidence_inspection/v1.schema.json"
MAX = 2**64 - 1


def unique(pairs):
    if len(dict(pairs)) != len(pairs):
        raise ValueError("duplicate key")
    return dict(pairs)


def encode(value):
    return json.dumps(value, separators=(",", ":")).encode() + b"\n"


def golden(name):
    return (FIXTURES / f"inspection_json_{name}.json").read_bytes()


def fixture(name):
    return list(map(json.loads, (FIXTURES / f"{name}.jsonl").read_bytes().splitlines()))


def decimal(value):
    number = int(value)
    assert 0 <= number <= MAX and str(number) == value
    return number


def validate(raw, validator):
    assert raw.isascii() and raw.endswith(b"\n") and raw.count(b"\n") == 1
    doc = json.loads(raw, object_pairs_hook=unique)
    validator.validate(doc)
    assert type(doc["report_version"]) is int
    data = doc["data"]
    assert type(data["artifact_schema_version"]) is int
    for field in ("requested_interval_ms", "discovery_warning_count", "skipped_container_count"):
        decimal(data[field])
    count = data["completed_sample_count"]
    assert type(data["requested_sample_count"]) is int
    assert type(count) is int and count <= data["requested_sample_count"]
    if data["terminal_outcome"] == "completed":
        assert count == data["requested_sample_count"]
    previous = None
    observations = 0
    for row in data["containers"]:
        identity = row["container_id"], row["cgroup_path"].encode()
        assert len(identity[1]) <= 4096 and (previous is None or previous < identity)
        previous = identity
        for field in ("samples_seen", "unavailable_samples", "complete_event_interval_count",
                      "reset_observation_count"):
            assert type(row[field]) is int
        seen = row["samples_seen"]
        observations += seen
        assert row["unavailable_samples"] <= seen <= count
        supports = []
        for field in ("oom_kills", "oom_events", "max_events", "high_events"):
            counter = row[field]
            support = counter["compatible_interval_count"]
            assert type(support) is int
            assert row["complete_event_interval_count"] <= support < seen
            if support:
                decimal(counter["lower_bound"])
            supports.append(support)
        assert row["reset_observation_count"] <= min(seen - 1, sum(supports))
    v2 = data["schema_v2"]
    if v2 is not None:
        assert (decimal(v2["invalid_container_id_entry_count"]) +
                decimal(v2["container_limit_omitted_entry_count"]) ==
                decimal(data["skipped_container_count"]))
        reference = json.loads(golden("start_v2"))["data"]["schema_v2"]["signals"]
        assert [x["metric"] for x in v2["signals"]] == [x["metric"] for x in reference]
        for metric in v2["signals"]:
            assert sum(decimal(metric[k]) for k in ("observed", "not_exposed", "unavailable")) == observations
    return data


def invalid_reports():
    raw = golden("complete")
    # Change one integer token at a time without changing its numerical value.
    for token in re.finditer(rb'"[a-z_]+":([0-9]+)(?=[,}])', raw):
        end = token.end(1)
        for suffix in (b".0", b"e0"):
            yield raw[:end] + suffix + raw[end:]
    yield raw.replace(b'"incomplete":false', b'"incomplete":false,"incomplete":false')
    for key, value in [("requested_interval_ms", "01"), ("discovery_warning_count", str(MAX+1)),
                       ("extra", True), ("incomplete", True), ("artifact_schema_version", 2)]:
        obj = json.loads(raw)
        obj["data"][key] = value
        yield encode(obj)
    for count, bound in [(0, "0"), (1, None), (3, "0"), (1, 0)]:
        obj = json.loads(raw)
        obj["data"]["containers"][0]["oom_kills"] = dict(
            lower_bound=bound, compatible_interval_count=count)
        yield encode(obj)
    for change in ("missing", "order", "total"):
        obj = json.loads(golden("start_v2"))
        signals = obj["data"]["schema_v2"]["signals"]
        if change == "missing":
            signals.pop()
        elif change == "order":
            signals.reverse()
        else:
            signals[-1]["unavailable"] = "1"
        yield encode(obj)


def check_cli(exe, directory, validator):
    command = [exe, "inspect", "evidence"]
    app = subprocess.check_output([exe, "--version"]).split()[1]

    def run(records, path=b"f", failure=False, example=None):
        (directory / os.fsdecode(path)).write_bytes(b"".join(map(encode, records)))
        proc = subprocess.run([*command, path, "--format", "json"], cwd=directory,
                              capture_output=True, timeout=60)
        if failure:
            text = subprocess.run([*command, path], cwd=directory, capture_output=True, timeout=60)
            assert proc.returncode == text.returncode == 1 and not proc.stdout
            assert proc.stderr == text.stderr and proc.stderr.startswith(b"Error:")
            return
        assert proc.returncode == 0 and not proc.stderr, proc.stderr
        if example:
            assert proc.stdout == golden(example).replace(b"0.13.0", app)
        return validate(proc.stdout, validator)

    for name in ("v1", "v2"):
        records = fixture("forecast_" + name)
        run(records[:1], example="start_" + name)
        for sample in records[1:4]:
            sample["containers"] = []
        assert run(records)["containers"] == []
    records = fixture("forecast_v1")
    run(records, example="complete")
    for path in (b"--format", b".//f ", b"f\n", b"a\xff"):
        value = run(records, path)["artifact_path"]
        assert value == ({"encoding": "hex", "value": "61ff"} if b"\xff" in path else
                         {"encoding": "utf8", "value": path.decode()})
    assert subprocess.check_output([*command, "--format"], cwd=directory)
    for outcome in ("failed", "interrupted"):
        failure = {"code": "output_write_failed", "detail": "write failed"} if outcome == "failed" else None
        terminal = dict(records[-1], outcome=outcome, completed_sample_count=0, failure=failure)
        data = run([records[0], terminal])
        assert data["terminal_outcome"] == outcome and not data["incomplete"]

    records[0].update(requested_interval_ms="0", application_version="legacy build")
    first = records[1]["containers"][0]
    first["cgroup_path"] = ""
    records[1]["containers"].append(dict(first, cgroup_path="\0/a"))
    data = run(records[:2])
    assert data["producer_application_version"] == "legacy build"
    assert data["requested_interval_ms"] == "0"
    assert [r["cgroup_path"] for r in data["containers"]] == ["", "\0/a"]
    records[1]["containers"].append(first)
    run(records[:2], failure=True)

    records = fixture("forecast_v1")
    samples = records[1:-1]
    values = ("8", "2", "5")
    assert len(samples) == len(values)
    for sample, value in zip(samples, values):
        sample["containers"][0]["memory"]["events"].update(high=value, oom=value)
    row = run(records)["containers"][0]
    assert row["reset_observation_count"] == 1
    assert row["high_events"] == dict(lower_bound="5", compatible_interval_count=2)
    records[2]["captured_at_utc"] = records[1]["captured_at_utc"]
    assert run(records)["containers"][0]["complete_event_interval_count"] == 1
    records[2]["containers"] = []
    assert run(records)["containers"][0]["high_events"]["lower_bound"] is None

    records = fixture("forecast_v2_not_exposed")
    records[1].update(invalid_container_id_entry_count="2", container_limit_omitted_entry_count="3")
    data = run(records)
    assert data["skipped_container_count"] == "5"
    by_name = {m["metric"]: m for m in data["schema_v2"]["signals"]}
    assert by_name["memory.current_bytes"]["not_exposed"] == "1"
    assert by_name["memory.max_bytes"]["not_exposed"] == "1"
    assert by_name["memory.psi.some"]["not_exposed"] == "2"
    records = fixture("forecast_v2")
    memory = records[2]["containers"][0]["memory"]
    memory["events"]["high"] = None
    memory["not_exposed_metrics"] = ["memory.events.high"]
    data = run(records)
    by_name = {m["metric"]: m for m in data["schema_v2"]["signals"]}
    assert by_name["memory.psi.some"]["unavailable"] == "3"
    row = data["containers"][0]
    assert row["unavailable_samples"] == 1 and row["complete_event_interval_count"] == 0
    assert row["high_events"]["lower_bound"] is None
    assert row["oom_events"] == dict(lower_bound="0", compatible_interval_count=2)

    records = fixture("forecast_v1")
    for i, sample in enumerate(records[1:4]):
        row = sample["containers"][0]
        sample["containers"] = [dict(row, container_id=f"{j:064x}") for j in range(i, 4096, 3)]
    assert len(run(records)["containers"]) == 4096
    args = [*command, directory / "f", "--format", "json"]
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
    records[3]["containers"].append(dict(row, container_id="f"*64))
    run(records, failure=True)


if __name__ == "__main__":
    if not __debug__ or version("jsonschema") != "4.23.0":
        raise RuntimeError("Use jsonschema 4.23.0 with Python assertions enabled")
    schema = json.loads(SCHEMA.read_bytes())
    Draft202012Validator.check_schema(schema)
    validator = Draft202012Validator(schema)
    for example in ("complete", "start_v1", "start_v2"):
        validate(golden(example), validator)
    for invalid in invalid_reports():
        try:
            validate(invalid, validator)
        except (AssertionError, ValueError, ValidationError):
            continue
        raise AssertionError(invalid)
    with tempfile.TemporaryDirectory() as tmp:
        check_cli(Path(sys.argv[1]).resolve(), Path(tmp), validator)
    print("ADR-096 offline checks passed")

#!/usr/bin/env python3
"""Test the exact verified Windows preview in a pinned independent Quick4 host."""
import argparse
import hashlib
import json
import math
import re
import subprocess
import sys
import zipfile
from pathlib import Path, PurePosixPath

SECONDS, INSTANCES, CYCLES = 60, 2, 40
CASES = ((44100, 512, True), (48000, 512, True), (96000, 256, True),
         (192000, 256, False), (192000, 256, True))
MODULE = "SkellGlitch.vst3/Contents/x86_64-win/SkellGlitch.vst3"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def extract_verified(archive, output, source, run_id, attempt):
    digest = sha(archive.read_bytes())
    expected = archive.with_suffix(archive.suffix + ".sha256").read_text().split()
    require(expected == [digest, archive.name], "Detached archive checksum mismatch")
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
        require(len(names) == len(set(n.casefold() for n in names)), "Duplicate archive path")
        for name in names:
            p = PurePosixPath(name)
            require(not p.is_absolute() and ".." not in p.parts and
                    "\\" not in name and ":" not in name and not name.endswith("/"), "Unsafe archive path")
        require(z.testzip() is None, "Corrupt preview archive")
        entries = {}
        for line in z.read("SHA256SUMS.txt").decode().splitlines():
            checksum, name = line.split("  ", 1)
            require(name not in entries and re.fullmatch(r"[a-f0-9]{64}", checksum), "Invalid checksum entry")
            entries[name] = checksum
        require(set(entries) == set(names) - {"SHA256SUMS.txt"}, "Incomplete embedded inventory")
        for name, checksum in entries.items():
            require(sha(z.read(name)) == checksum, f"Checksum mismatch: {name}")
        manifest = json.loads(z.read("release-manifest.json"))
        for key, value in (("source_sha", source), ("workflow_run_id", run_id),
                           ("workflow_run_attempt", attempt), ("platform", "windows-x64"),
                           ("product", "SkellGlitch"), ("version", "1.7.3")):
            require(str(manifest.get(key)) == value, f"Manifest {key} mismatch")
        require(entries.get(MODULE) == manifest.get("module_sha256") and MODULE in entries,
                "Module provenance mismatch")
        output.mkdir(parents=True, exist_ok=False)
        for name in names:
            path = output.joinpath(*PurePosixPath(name).parts)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(z.read(name))
    return digest, output / "SkellGlitch.vst3"


def fixture(native):
    return [{"index": i, "name": name, "value": value} for i, name, value in (
        (93, "Native rack (47 samples)", int(native)), (94, "Reverse / Gate enabled", 1),
        (95, "Skell Beat / Glitch mix", 1), (96, "Native filter mix", 1))]


def validate_report(report, rate, block, native):
    expected_blocks = (SECONDS * rate + block - 1) // block
    for key, value in (("plugin", "SkellGlitch"), ("version", "1.7.3"),
                       ("sample_rate", rate), ("block_size", block), ("instances", INSTANCES),
                       ("planned_blocks", expected_blocks), ("blocks", expected_blocks),
                       ("requested_cycles", CYCLES), ("editor_opens", CYCLES), ("editor_closes", CYCLES),
                       ("deadline_misses", 0), ("nonfinite_samples", 0), ("samples_above_full_scale", 0),
                       ("state_parameter_failures", 0), ("fixture_parameters", 4), ("fixture_writes", 8),
                       ("reported_latency_samples", 47 if native else 0)):
        require(report.get(key) == value, f"{key}: expected {value}, got {report.get(key)}")
    require(report.get("passed") is True, "Independent host failed")
    require(report.get("state_parameters_expected", 0) > 0 and
            report.get("state_parameters_checked") == report["state_parameters_expected"], "Incomplete state recall")
    require(len(report.get("lifecycle", [])) == CYCLES and
            all(x.get("closed_during_playback") is True for x in report["lifecycle"]), "Incomplete active lifecycle")
    require(math.isfinite(report["rms"]) and report["rms"] > 0, "Silent/invalid output")
    require(math.isfinite(report["max_us"]) and 0 < report["max_us"] <= block * 1e6 / rate,
            "Maximum callback exceeded the unmodified budget")
    require(report.get("deadline_miss_details") == [], "Unreported deadline misses")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--archive", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--source", required=True)
    p.add_argument("--run-id", required=True)
    p.add_argument("--attempt", required=True)
    p.add_argument("--host", type=Path)
    args = p.parse_args()
    digest, bundle = extract_verified(args.archive.resolve(), args.out / "package", args.source, args.run_id, args.attempt)
    if args.host is None:
        print(f"Archive verified: {digest}")
        return 0
    outcomes = []
    for rate, block, native in CASES:
        case = f"{rate}-{block}-{'native' if native else 'legacy'}"
        out = args.out / case
        out.mkdir()
        config = out / "fixture.json"
        config.write_text(json.dumps(fixture(native)), encoding="utf-8")
        error = None
        try:
            with (out / "host.log").open("w", encoding="utf-8") as log:
                result = subprocess.run([str(args.host.resolve()), str(bundle.resolve()), str(out.resolve()),
                                         str(rate), str(block), str(SECONDS), str(INSTANCES), str(CYCLES),
                                         str(config.resolve())], stdout=log, stderr=subprocess.STDOUT, timeout=180)
            report = json.loads((out / "host-native.json").read_text(encoding="utf-8"))
            validate_report(report, rate, block, native)
            require(result.returncode == 0, f"Host exit {result.returncode}")
        except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as exc:
            error = str(exc)
        outcomes.append({"case": case, "passed": error is None, "error": error})
        print(outcomes[-1], flush=True)
    (args.out / "summary.json").write_text(json.dumps({"source": args.source, "archive_sha256": digest,
                                                      "cases": outcomes}, indent=2), encoding="utf-8")
    return 0 if all(x["passed"] for x in outcomes) else 1


if __name__ == "__main__":
    sys.exit(main())

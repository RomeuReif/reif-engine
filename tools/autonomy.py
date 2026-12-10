#!/usr/bin/env python3
"""Measure the deterministic Studio and network missions against one configured CMake build."""
import argparse
import json
import platform
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

# The test runner and this benchmark drive the same public MCP and network interfaces.
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from mcp_studio import mission as studio_mission
from survival_mission import mission as survival_mission


def binary(build, name, configuration):
    suffix = ".exe" if platform.system() == "Windows" else ""
    for candidate in (build / (name+suffix), build / configuration / (name+suffix)):
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"missing {name} in {build}")


def transaction_counts(transcript):
    previews, applied, reverted = {}, set(), set()
    for entry in transcript:
        params = entry["request"].get("params", {})
        result = entry.get("response", {}).get("result", {}).get("structuredContent", {}).get("data", {})
        tool = params.get("name")
        if tool in ("studio_preview", "streaming_preview") and "transaction" in result:
            previews[result["transaction"]] = "control" if tool == "streaming_preview" else "mission"
        if result.get("status") == "applied":
            applied.add(result["transaction"])
        if result.get("status") == "reverted":
            reverted.add(result["transaction"])
    return {"applied": len(applied), "revertCalls": len(reverted),
            "plannedReversals": sum(previews.get(item) == "control" for item in applied & reverted),
            "unplannedReversals": sum(previews.get(item) != "control" for item in applied & reverted)}


def save(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def execute(args):
    build, out = args.build.resolve(), args.output.resolve()
    if (out / "autonomy.json").exists():
        raise ValueError("use a fresh output directory for each measurement")
    out.mkdir(parents=True, exist_ok=True)
    started = time.monotonic()
    configure_info = subprocess.run([args.cmake, "--build", str(build), "--config", args.configuration,
                                     "--parallel", str(args.jobs)], capture_output=True, text=True, check=False)
    (out / "build.log").write_text(configure_info.stdout + configure_info.stderr, encoding="utf-8")
    build_seconds = time.monotonic() - started
    test = None
    if configure_info.returncode == 0:
        test = subprocess.run([args.ctest, "--test-dir", str(build), "-C", args.configuration,
                               "--output-on-failure", "-j", str(args.jobs)], capture_output=True, text=True, check=False)
        (out / "ctest.log").write_text(test.stdout + test.stderr, encoding="utf-8")
    green_seconds = time.monotonic() - started
    green = test is not None and test.returncode == 0
    report = {"version": 1, "system": platform.platform(), "configuration": args.configuration,
              "driver": "deterministic mission runners", "backend": args.backend,
              "coverage": ["Studio cabin over MCP", "two-agent survival and MCP validation"],
              "definition": "timings include local process startup and verification; human counts are for uncoupled scripted execution after setup",
              "build": {"green": green, "compileSeconds": round(build_seconds, 4),
                        "timeToGreenSeconds": round(green_seconds, 4) if green else None},
              "missions": []}
    if not green:
        save(out / "autonomy.json", report)
        return report

    studio = binary(build, "reifmcp", args.configuration)
    world = binary(build, "world", args.configuration)
    server = binary(build, "reifnet", args.configuration)
    samples = ROOT / "samples"
    for number in range(1, args.runs+1):
        for mission_name in ("studio-cabin", "multiplayer-survival"):
            target = out / f"{number:02d}-{mission_name}"
            begin = time.monotonic()
            row = {"run": number, "name": mission_name, "humanInterventions": 0,
                   "applied": 0, "revertCalls": 0, "plannedReversals": 0, "unplannedReversals": 0}
            try:
                if mission_name == "studio-cabin":
                    result = studio_mission(studio, samples, target, args.backend != "none", test_conflict=False)
                else:
                    result = survival_mission(server, world, studio, samples / "network/survival.world.json",
                                              samples / "network/survival.mission.json", target, args.backend)
                row["passed"] = result["ok"]
            except Exception as error:
                row["passed"] = False
                row["error"] = str(error)
            if mission_name == "studio-cabin" and (target / "transcript.json").exists():
                row.update(transaction_counts(json.loads((target / "transcript.json").read_text(encoding="utf-8"))))
            row["seconds"] = round(time.monotonic() - begin, 4)
            report["missions"].append(row)
            # Keep a readable checkpoint if a later mission is interrupted.
            save(out / "autonomy.json", report)

    rows = report["missions"]
    applied = sum(row["applied"] for row in rows)
    planned = sum(row["plannedReversals"] for row in rows)
    unplanned = sum(row["unplannedReversals"] for row in rows)
    report["summary"] = {
        "attempts": len(rows), "passed": sum(row["passed"] for row in rows),
        "humanInterventions": sum(row["humanInterventions"] for row in rows),
        "medianSecondsByMission": {
            name: round(statistics.median(row["seconds"] for row in rows if row["name"] == name), 4)
            for name in ("studio-cabin", "multiplayer-survival")
        },
        "applied": applied, "plannedReversals": planned, "unplannedReversals": unplanned,
        "allReversalRate": (planned+unplanned)/applied if applied else None,
        "unplannedReversalRate": unplanned/applied if applied else None,
    }
    save(out / "autonomy.json", report)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--backend", choices=("none", "cpu", "gpu"), default="none")
    parser.add_argument("--cmake", default=shutil.which("cmake") or "cmake")
    parser.add_argument("--ctest", default=shutil.which("ctest") or "ctest")
    args = parser.parse_args()
    if not 1 <= args.runs <= 30 or not 1 <= args.jobs <= 64:
        parser.error("expected 1..30 runs and 1..64 jobs")
    result = execute(args)
    print(json.dumps({"build": result["build"], "summary": result.get("summary")}, ensure_ascii=False, indent=2))
    return 0 if result["build"]["green"] and all(row["passed"] for row in result["missions"]) else 1


if __name__ == "__main__":
    raise SystemExit(main())

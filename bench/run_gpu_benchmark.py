#!/usr/bin/env python3
"""Run the Phase 1.3 benchmark unchanged and collect comparable evidence."""
import argparse
import hashlib
import json
import platform
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCENE = Path("samples/expedition/expedition.world.json")
REPLAY = Path("bench/expedition-reference.replay.json")


def write_json(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def run_world(executable, root, folder, name, *args, allowed=(0,)):
    result = subprocess.run([str(executable), *(str(a) for a in args)], cwd=root,
                            capture_output=True, encoding="utf-8", errors="replace",
                            timeout=600, check=False)
    (folder / (name + ".json")).write_text(result.stdout, encoding="utf-8")
    if result.stderr:
        (folder / (name + ".stderr.txt")).write_text(result.stderr, encoding="utf-8")
    if result.returncode not in allowed:
        raise RuntimeError(f"{name} returned {result.returncode}; see {folder / (name + '.json')}")
    data = json.loads(result.stdout)
    if data.get("ok") is not True:
        raise RuntimeError(f"{name} failed; see {folder / (name + '.json')}")
    return result.returncode, data


def os_and_adapters():
    details = {"system": platform.system(), "release": platform.release(), "version": platform.version(),
               "machine": platform.machine()}
    if details["system"] == "Linux":
        try:
            details["distribution"] = platform.freedesktop_os_release().get("PRETTY_NAME")
        except OSError:
            pass
        adapters = []
        for device in sorted(Path("/sys/bus/pci/devices").glob("*")):
            try:
                if (device / "class").read_text().strip().startswith("0x03"):
                    adapters.append({"pci": device.name, "vendorId": (device / "vendor").read_text().strip(),
                                     "deviceId": (device / "device").read_text().strip()})
            except OSError:
                continue
        details["pciDisplayAdapters"] = adapters
        details["drmNodes"] = sorted(p.name for p in Path("/dev/dri").glob("*"))
        details["nvidiaNodes"] = sorted(p.name for p in Path("/dev").glob("nvidia[0-9]*"))
    if details["system"] == "Windows":
        command = ("Get-CimInstance Win32_VideoController | "
                   "Select-Object Name,DriverVersion,PNPDeviceID | ConvertTo-Json -Compress")
        try:
            result = subprocess.run(["powershell.exe", "-NoProfile", "-Command", command],
                                    capture_output=True, timeout=25, check=True)
            details["videoControllers"] = json.loads(result.stdout.decode("utf-8", errors="replace"))
        except (OSError, subprocess.SubprocessError, ValueError) as error:
            details["videoControllersError"] = str(error)
    return details


def mean_cpu(benchmark):
    simulation, submission = benchmark["cpuSimulation"], benchmark["cpuSubmit"]
    if simulation["samples"] != submission["samples"] or simulation["samples"] != benchmark["frames"]:
        raise RuntimeError("CPU timing counts do not match the benchmark frame count")
    return simulation["meanMs"] + submission["meanMs"]


def collect(executable, folder, root=ROOT, expected_renderer=None):
    folder.mkdir(parents=True, exist_ok=False)
    environment = os_and_adapters()
    write_json(folder / "system.json", environment)
    code, bench = run_world(executable, root, folder, "benchmark", "benchmark", SCENE, 600, 120,
                            "--require-60", allowed=(0, 3))
    if bench.get("resolution") != [1280, 720] or (bench.get("frames"), bench.get("warmupFrames")) != (600, 120):
        raise RuntimeError("benchmark configuration differs from the reference")
    if expected_renderer and (bench["softwareRenderer"] or
                              expected_renderer.casefold() not in bench["renderer"].casefold()):
        raise RuntimeError(f"expected physical renderer matching {expected_renderer!r}, "
                           f"got {bench['renderer']!r}; raw output kept in benchmark.json")
    _, listing = run_world(executable, root, folder, "initial-entities", "list", SCENE)
    _, replay = run_world(executable, root, folder, "replay-result", "replay", SCENE, REPLAY)
    if [point["tick"] for point in replay["markers"]] != [120, 720] or replay["final"]["tick"] != 720:
        raise RuntimeError("replay does not match the benchmark simulation steps")
    (folder / "reference.replay.json").write_bytes((root / REPLAY).read_bytes())
    _, capture = run_world(executable, root, folder, "capture-result", "render", SCENE, folder / "reference.bmp",
                           "gpu", REPLAY, "fim-da-medicao")
    if capture.get("backend") != "gpu" or capture.get("device") != bench.get("renderer"):
        raise RuntimeError("the replay capture used a different renderer")
    entities = Counter("streamCell" if item["id"].startswith("@cell/") else "other" for item in listing["entities"])
    result = {"scene": SCENE.as_posix(), "sceneManifestSha256": sha256(root / SCENE),
              "replaySha256": sha256(root / REPLAY), "binarySha256": sha256(executable),
              "softwareRenderer": bench["softwareRenderer"],
              "recognizedHardwareRenderer": bench["recognizedHardwareRenderer"],
              "glVendor": bench["vendor"], "renderer": bench["renderer"], "glVersionAndDriver": bench["driver"],
              "engineVersion": bench["engineVersion"], "resolution": bench["resolution"],
              "measuredFrames": bench["frames"], "warmupFrames": bench["warmupFrames"],
              "vsyncDisabled": bench["vsyncDisabled"], "averageFps": bench["averageFps"],
              "frameP95Ms": bench["frameWall"]["p95Ms"], "cpuMeanMs": mean_cpu(bench),
              "cpuSimulation": bench["cpuSimulation"], "cpuSubmit": bench["cpuSubmit"],
              "gpuTimestamps": bench["gpuTimestamps"], "averageTriangles": bench["averageTriangles"],
              "initialEcsEntityCounts": dict(entities),
              "streamingInitial": replay["initial"]["streaming"], "streamingFinal": replay["final"]["streaming"],
              "originalBenchmarkExitCode": code, "original60FpsVerdict": bench["acceptance60Fps"],
              "system": environment, "capture": "reference.bmp"}
    write_json(folder / "result.json", result)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--world", type=Path, required=True, help="compiled Release world executable")
    parser.add_argument("--out", type=Path, required=True, help="new directory for this run")
    parser.add_argument("--reference-root", type=Path, default=ROOT,
                        help="checkout containing the benchmark reference scene and replay")
    parser.add_argument("--expect-renderer", help="require a physical renderer matching this substring")
    args = parser.parse_args()
    try:
        data = collect(args.world.resolve(strict=True), args.out.resolve(),
                       args.reference_root.resolve(strict=True), args.expect_renderer)
    except (OSError, ValueError, RuntimeError, KeyError, subprocess.SubprocessError) as error:
        print(f"Benchmark evidence incomplete: {error}", file=sys.stderr)
        return 1
    print(json.dumps(data, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

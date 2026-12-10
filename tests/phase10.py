"""Validate the 1.0 asset and Studio authoring paths."""
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path
from zipfile import ZipFile


def main(studio, pipeline, sample, work, video):
    work, sample = Path(work), Path(sample)
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    project = work / "project"
    shutil.copytree(sample, project)
    scene, recipe = project / "scene.json", work / "crate.recipe.json"
    cooked, package, duplicate = work / "cooked", work / "assets.reifpack", work / "assets-second.reifpack"
    actor_before = json.loads(scene.read_text(encoding="utf-8"))
    source = "bancada.obj"
    env = os.environ.copy()
    env.setdefault("SDL_VIDEODRIVER", "offscreen")

    def call(*arguments, accepted=True):
        result = subprocess.run([str(arg) for arg in arguments], check=False, env=env,
                                capture_output=True, encoding="utf-8", timeout=20)
        data = json.loads(result.stdout)
        assert (result.returncode == 0) == accepted, (data, result.stderr)
        return data

    def asset(*args, accepted=True):
        return call(sys.executable, pipeline, *args, accepted=accepted)

    def patch(operations, accepted=True):
        current = call(studio, "inspect", scene)
        request = work / "patch.json"
        request.write_text(json.dumps({"schemaVersion": 1, "baseRevision": current["revision"],
                                       "operations": operations}), encoding="utf-8")
        return call(studio, "apply", scene, request, accepted=accepted)

    asset("import", project, source, "bench", recipe)
    obj = project / source
    original = obj.read_bytes()
    obj.write_bytes(original + b"\n# modified\n")
    assert "changed" in asset("cook", studio, project, recipe, cooked, accepted=False)["error"]
    obj.write_bytes(original)
    mesh = asset("cook", studio, project, recipe, cooked)
    asset("package", cooked, package)
    asset("package", cooked, duplicate)
    assert duplicate.read_bytes() == package.read_bytes()
    manifest = asset("verify", package)
    assert manifest["files"]["bench.rmesh"] == mesh["sha256"]
    bad = work / "bad.reifpack"
    with ZipFile(package) as original_package, ZipFile(bad, "w") as bad_package:
        bad_package.writestr("manifest.json", original_package.read("manifest.json"))
        bad_package.writestr("bench.rmesh", b"changed")
    assert "hash mismatch" in asset("verify", bad, accepted=False)["error"]
    with ZipFile(package) as archive:
        (project / "bench.rmesh").write_bytes(archive.read("bench.rmesh"))

    patch([
        {"op": "add", "id": "test.bench", "label": "Bench", "asset": "bench.rmesh",
         "position": [0, 0, 2], "solid": True},
        {"op": "prefab-save", "prefab": "bench", "entity": "test.bench"},
        {"op": "prefab-instance", "prefab": "bench", "id": "test.child", "position": [1, 0, 2]},
        {"op": "reparent", "entity": "test.child", "parent": "test.bench"},
        {"op": "transform", "entity": "test.bench", "position": [1, 0, 2], "rotation": [0, 90, 0]},
    ])
    result = call(studio, "inspect", scene)
    rows = {row["id"]: row for row in result["entities"]}
    child = rows["test.child"]
    assert child["prefab"] == "bench" and child["parent"] == "test.bench"
    assert abs(child["position"][0] - 1) < 0.01 and abs(child["position"][2] - 1) < 0.01, child
    assert abs(child["rotation"][1] - 90) < 0.01
    assert len(rows) == len(actor_before["entities"]) + 2
    before = scene.read_bytes()
    conflict = patch([{"op": "reparent", "entity": "test.bench", "parent": "test.child"}], accepted=False)
    assert "cycle" in conflict["message"] and before == scene.read_bytes()
    if video == "ON":
        frame = work / "studio-prefab.bmp"
        call(studio, "capture", scene, frame, "scene")
        assert frame.read_bytes()[:2] == b"BM"
    patch([{"op": "remove", "entity": "test.bench"}])
    assert "parent" not in next(row for row in call(studio, "inspect", scene)["entities"]
                               if row["id"] == "test.child")
    (work / "validation.json").write_text(json.dumps({"asset": manifest, "instance": child,
        "cycleRejected": True, "preservedScene": True, "packageDeterministic": True}, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:])

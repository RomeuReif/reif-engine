"""A native stdio client authors terrain, a cabin, collision, rig and streaming."""
import json
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from mcp_client import Client


def mission(binary, samples, target, video, test_conflict=True):
    project = target / "samples"
    target.mkdir(parents=True, exist_ok=True)
    shutil.copytree(samples, project, dirs_exist_ok=True)
    scene = "samples/outpost/scene.json"
    manifest = next((project / "physics").glob("*.world.json"))
    world = manifest.relative_to(target).as_posix()
    expedition = "samples/expedition/expedition.world.json"
    original = (target / scene).read_bytes()
    transcript = []
    try:
        with Client(binary, target, transcript) as agent:
            before = agent.tool("studio_inspect", scene=scene)
            assert "cabin.agent" not in [row["id"] for row in before["scene"]["entities"]]
            operations = [
                {"op": "prefab-save", "prefab": "agent.cabin", "entity": "cabin"},
                {"op": "prefab-instance", "prefab": "agent.cabin", "id": "cabin.agent",
                 "label": "Cabana do agente", "position": [-4.3, 0, -2.5]},
                {"op": "mesh", "entity": "cabin.agent", "asset": "posto.obj"},
                {"op": "transform", "entity": "cabin.agent", "scale": 0.38,
                 "solid": True, "rotation": [0, 0, 0],
                 "collisionBoxes": [{"min": [-2.4, 0, -0.85], "max": [2.4, 2.9, 1.2]}]},
                {"op": "sculpt", "x": 24, "z": 29, "radius": 1, "delta": 0.15},
                {"op": "pose", "bone": "head", "rotation": [0, 7, 0]},
                {"op": "weight", "vertex": 0, "weights": [{"bone": "hips", "weight": 1.0}]},
            ]
            preview = agent.tool("studio_preview", scene=scene, operations=operations)
            assert (target / scene).read_bytes() == original
            if test_conflict:
                (target / scene).write_bytes(original + b" ")
                agent.tool("apply_diff", transaction=preview["transaction"], error="revision conflict")
                (target / scene).write_bytes(original)
            agent.tool("apply_diff", transaction=preview["transaction"])
            updated = agent.tool("studio_inspect", scene=scene)
            assert updated["scene"]["colliderCount"] == before["scene"]["colliderCount"] + 1
            validation = agent.tool("studio_validate", world=world,
                                    replay="samples/physics/cabin-mcp.replay.json",
                                    transaction=preview["transaction"], backend="cpu" if video else "none")
            assert validation["ok"], validation["replay"]["checks"]
            if video:
                assert (target / validation["capture"]["file"]).read_bytes()[:2] == b"BM"
                for mode in ("weights", "colliders"):
                    frame = agent.tool("studio_capture", scene=scene, mode=mode)
                    assert (target / frame["file"]).read_bytes()[:2] == b"BM"
            agent.tool("streaming_preview", world=expedition, cell=[0, 0],
                       samples=[{"x": 0, "z": 2, "height": 0}], error="interior")
            preview_cell = agent.tool("streaming_preview", world=expedition, cell=[0, 0],
                                      samples=[{"x": 4, "z": 4, "height": 1.25}])
            agent.tool("apply_diff", transaction=preview_cell["transaction"])
            assert json.loads((target / preview_cell["scene"]).read_text())["heights"][56] == 1.25
            agent.tool("revert", transaction=preview_cell["transaction"])
            preview_radius = agent.tool("streaming_preview", world=expedition, radius=2)
            agent.tool("apply_diff", transaction=preview_radius["transaction"])
            assert json.loads((target / expedition).read_text())["streaming"]["radius"] == 2
            agent.tool("revert", transaction=preview_radius["transaction"])
        return validation
    finally:
        (target / "transcript.json").write_text(json.dumps(transcript, indent=2), encoding="utf-8")


if __name__ == "__main__":
    result = mission(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4] == "ON")
    print(json.dumps({"ok": result["ok"], "report": result["report"], "capture": result["capture"]}))

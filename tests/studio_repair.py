"""Reproduce the key mission failure, then verify an isolated MCP repair."""
import json
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from mcp_client import Client


def main(binary, source, output, video):
    output = Path(output)
    if output.exists():
        shutil.rmtree(output)
    shutil.copytree(source, output)
    scene = output / "scene.json"

    def load(name):
        return json.loads((output / name).read_bytes())

    replay_paths = [f"rules/key-{suffix}.json" for suffix in ("denied-gate", "denied-safe", "complete")]
    cases = [{"replay": path} for path in replay_paths]
    cases[-1]["capture"] = "third"
    trace = []
    with Client(binary, output, trace) as agent:
        setup = agent.tool("studio_preview", scene=scene.name, operations=(
            load("rules/key.operations.json") + load("repair/blocked-collider.operations.json")))
        agent.tool("apply_diff", transaction=setup["transaction"])
        broken = scene.read_bytes()
        (output / "scene-broken.json").write_bytes(broken)
        baseline = agent.tool("studio_play", scene=scene.name, replay=replay_paths[-1],
                              transaction=setup["transaction"], capture="third")
        diagnosis = agent.tool("studio_diagnose", scene=scene.name, target="crowbar")
        assert not baseline["ok"] and not baseline["complete"]
        assert diagnosis == baseline["steps"][0]["diagnostic"]
        assert diagnosis["reason"] == "occluded" and diagnosis["distance"] < 1.85
        assert diagnosis["clearance"] < 0.89 and diagnosis["tick"] == 0
        entities = agent.tool("studio_inspect", scene=scene.name)["scene"]["entities"]
        support = next(row for row in entities if row["id"] == "shed_support")
        assert support["collisionBoxes"][0]["max"][0] == 2.0

        patch = load("repair/fit-collider.operations.json")
        repair = agent.tool("studio_preview", scene=scene.name, operations=patch)
        transaction = repair["transaction"]
        agent.tool("studio_verify", error="duplicate replay case", transaction=transaction,
                   cases=[cases[0], cases[0]])
        (output / "assertionless.json").write_text('[{"op":"inspect","target":"crowbar"}]', encoding="utf-8")
        empty = agent.tool("studio_verify", transaction=transaction, cases=[{"replay":"assertionless.json"}])
        assert not empty["ok"] and empty["cases"][0]["error"] == "replay contains no assertions"

        # A test which only exercises the winning path would accept an unlocked gate.
        bypass = agent.tool("studio_preview", scene=scene.name, operations=patch + [
            {"op":"transform","entity":"gate","rules":{}}])
        rejected = agent.tool("studio_verify", transaction=bypass["transaction"], cases=cases)
        assert not rejected["ok"] and [case["ok"] for case in rejected["cases"]] == [False, True, True]
        assert load(rejected["report"]) == rejected
        assert scene.read_bytes() == broken

        verified = agent.tool("studio_verify", transaction=transaction, cases=cases)
        assert verified["ok"] and load(verified["report"]) == verified
        assert agent.tool("read_state") == baseline["state"]
        assert scene.read_bytes() == broken
        for case in verified["cases"]:
            detail = load(case["report"])
            assert detail["edit"] == repair and detail["sceneRevision"] == verified["sceneRevision"]
            assert detail["mode"] == "preview" and len(detail["checks"]) == case["checks"] > 0
        denied_gate, denied_safe, success = [load(case["report"]) for case in verified["cases"]]
        assert denied_gate["steps"][1]["diagnostic"]["reason"] == "requires_item"
        assert any(step.get("event") == "requires_item" for step in denied_safe["steps"])
        assert success["state"]["player"]["inventory"]["key"] == 1
        assert success["state"]["objects"]["gate"]["state"] == "open"
        assert success["state"]["objects"]["radio"]["state"] == "complete"

        for result in (baseline, success):
            capture = result["capture"]
            assert capture["status"] == ("saved" if video == "ON" else "unavailable")
            if video == "ON":
                assert (output / capture["file"]).read_bytes()[:2] == b"BM"

        agent.tool("apply_diff", transaction=transaction)
        applied = agent.tool("studio_play", scene=scene.name, replay=replay_paths[-1], transaction=transaction)
        assert applied["state"] == success["state"] and applied["sceneRevision"] == verified["sceneRevision"]
        agent.tool("studio_verify", error="revision conflict", transaction=bypass["transaction"], cases=cases)
        (output / "scene-repaired.json").write_bytes(scene.read_bytes())
        agent.tool("revert", transaction=transaction)
        assert scene.read_bytes() == broken

    for name, report in (("baseline", baseline), ("rejected", rejected), ("verified", verified), ("applied", applied)):
        (output / f"{name}.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    (output / "mcp-transcript.json").write_text(json.dumps(trace, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:])

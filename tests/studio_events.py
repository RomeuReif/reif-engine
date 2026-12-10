"""Check NPC patrol, defeat and deterministic drop scheduling through native Studio MCP."""
import json
import math
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from mcp_client import Client


def main(executable, studio, source, output, video):
    source, output = Path(source), Path(output)
    output.mkdir(parents=True, exist_ok=True)
    for case, branches in {"timed": ("complete",), "patrol": ("no-death", "complete")}.items():
        target = output / case
        if target.exists():
            shutil.rmtree(target)
        shutil.copytree(source, target)
        scene = target / "scene.json"
        transcript = []
        with Client(executable, target, transcript) as agent:
            operations = json.loads((target / "events" / f"{case}.operations.json").read_bytes())
            revision = scene.read_bytes()
            agent.tool("studio_preview", error="spawn source must be an NPC", scene="scene.json",
                       operations=[{"op":"transform","entity":"supply.1","interaction":"item",
                                    "rules":{"grantsItem":"supply"},"spawn":{"afterDeath":"door"}}])
            preview = agent.tool("studio_preview", scene="scene.json", operations=operations)
            assert scene.read_bytes() == revision
            agent.tool("apply_diff", transaction=preview["transaction"])
            for branch in branches:
                replay = f"events/{case}-{branch}.json"
                result = agent.tool("studio_play", scene="scene.json", replay=replay,
                                    capture="third" if video == "ON" else "none")
                (target / f"{branch}.result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
                assert result["ok"], {"case":case,"branch":branch,"checks":result["checks"]}
                assert result["complete"] == (branch == "complete"), result
                assert agent.tool("read_state") == result["state"]
                if video == "ON":
                    assert (target / result["capture"]["file"]).read_bytes()[:2] == b"BM"
                cli = subprocess.run([studio,"simulate",str(scene),str(target / replay)],
                                     check=True,capture_output=True,text=True,timeout=20)
                assert json.loads(cli.stdout)["checkpoints"] == result["checkpoints"]
                spans = result["checkpoints"]
                if case == "timed":
                    assert spans["before"]["tick"] - spans["death"]["tick"] == 299
                    assert spans["spawn"]["tick"] - spans["death"]["tick"] == 300
                    assert spans["death"]["objects"]["npc"]["position"] == spans["spawn"]["objects"]["loot_bag"]["position"]
                elif branch == "no-death":
                    assert spans["start"]["objects"]["infected"]["position"] != spans["patrol"]["objects"]["infected"]["position"]
                    assert spans["patrol"]["objects"]["infected"]["waypoint"] > 0
                else:
                    objects = spans["death-and-spawn"]["objects"]
                    npc, crate = objects["infected"], objects["crate"]
                    assert not npc["alive"] and npc["deathTick"] == crate["spawnTick"]
                    assert math.isclose(crate["position"][0]-npc["position"][0],5,abs_tol=1e-6)
                    assert crate["position"][2] == npc["position"][2]
                    assert result["state"]["objects"]["crate"]["exists"]
                    assert not result["state"]["objects"]["crate"]["visible"]
            if case == "timed" and video == "ON":
                spawn_replay = target / "capture-spawn.json"
                steps = json.loads((target / "events/timed-complete.json").read_text())
                until = next(i for i, step in enumerate(steps) if step.get("name") == "spawn")
                spawn_replay.write_text(json.dumps(steps[:until+1]), encoding="utf-8")
                result = agent.tool("studio_play", scene="scene.json", replay=spawn_replay.name, capture="third")
                assert result["ok"] and result["state"]["objects"]["loot_bag"]["visible"]
                (target / "spawn.result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
            (target / "scene-authored.json").write_bytes(scene.read_bytes())
            agent.tool("revert", transaction=preview["transaction"])
            assert scene.read_bytes() == revision
        (target / "mcp-transcript.json").write_text(json.dumps(transcript, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:])

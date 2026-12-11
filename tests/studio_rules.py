"""Exercise the authored interaction rules through MCP and native Studio replays."""
import json
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from mcp_client import Client


def main(executable, studio, source, output, video):
    source, output = Path(source), Path(output)
    output.mkdir(parents=True, exist_ok=True)
    for case, branches in {"key":["denied-gate","denied-safe","complete"],
                           "fire":["denied","complete"]}.items():
        target = output / case
        if target.exists():
            shutil.rmtree(target)
        shutil.copytree(source, target)
        scene = target / "scene.json"
        original = scene.read_bytes()
        transcript = []
        with Client(executable, target, transcript) as agent:
            definition = json.loads((target / "rules" / f"{case}.operations.json").read_bytes())
            agent.tool("studio_preview", error="required item has no source", scene="scene.json",
                       operations=[{"op":"transform","entity":"door","rules":{"requiresItem":"no-source"}}])
            agent.tool("studio_preview", error="interaction dependency has no reachable source", scene="scene.json",
                       operations=[{"op":"transform","entity":"door","rules":{"requiresEntity":"radio"}},
                                   {"op":"transform","entity":"radio","rules":{"requiresEntity":"door"}}])
            preview = agent.tool("studio_preview", scene="scene.json", operations=definition)
            assert scene.read_bytes() == original
            agent.tool("apply_diff", transaction=preview["transaction"])
            for branch in branches:
                replay = f"rules/{case}-{branch}.json"
                result = agent.tool("studio_play", scene="scene.json", replay=replay,
                                    capture="third" if video == "ON" else "none")
                (target / f"{branch}.result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
                assert result["ok"], {"branch":branch,"checks":result["checks"],"steps":result["steps"]}
                assert result["complete"] == (branch == "complete"), result
                assert agent.tool("read_state") == result["state"]
                if branch == "denied-gate":
                    gate, radio = [step["diagnostic"] for step in result["steps"] if step["op"] == "use"]
                    assert gate["reason"] == "requires_item" and gate["requirements"]["item"] == {"id":"key","owned":0}
                    assert radio["reason"] == "requires_entity"
                    assert radio["requirements"]["entity"] == {"id":"gate","satisfied":False}
                if branch == "denied-safe":
                    safe = result["steps"][0]["diagnostic"]
                    assert safe["reason"] == "out_of_reach" and safe["distance"] > 1.85
                if video == "ON":
                    assert (target / result["capture"]["file"]).read_bytes()[:2] == b"BM"
                cli = subprocess.run([studio,"simulate",str(scene),str(target / replay)],
                                     capture_output=True, text=True, timeout=15)
                assert cli.returncode == 0 and json.loads(cli.stdout)["state"] == result["state"]
            invalid = target / "failed-check.json"
            invalid.write_text('[{"op":"assert","path":"/objects/radio/state","equals":"complete"}]')
            cli = subprocess.run([studio,"simulate",str(scene),str(invalid)],capture_output=True,text=True,timeout=15)
            assert cli.returncode == 1 and json.loads(cli.stdout)["ok"] is False
            (target / "scene-authored.json").write_bytes(scene.read_bytes())
            agent.tool("revert", transaction=preview["transaction"])
            assert scene.read_bytes() == original
        (target / "mcp-transcript.json").write_text(json.dumps(transcript, indent=2), encoding="utf-8")


    target = output / "diagnostics"
    if target.exists():
        shutil.rmtree(target)
    shutil.copytree(source, target)
    scene, replay = "scene.json", "diagnostics/replay.json"
    original = (target / scene).read_bytes()
    transcript = []
    with Client(executable, target, transcript) as agent:
        operations = json.loads((target / "events/timed.operations.json").read_bytes())
        operations += json.loads((target / "diagnostics/operations.json").read_bytes())
        preview = agent.tool("studio_preview", scene=scene, operations=operations)
        transaction = preview["transaction"]
        agent.tool("studio_play", error="transaction is not applied", scene=scene, replay=replay,
                   transaction=transaction)
        agent.tool("apply_diff", transaction=transaction)
        (target / "other-scene.json").write_bytes((target / scene).read_bytes())
        agent.tool("studio_play", error="transaction does not belong", scene="other-scene.json",
                   replay=replay, transaction=transaction)
        probe = agent.tool("studio_diagnose", scene=scene, target="blocked_item")
        report = agent.tool("studio_play", scene=scene, replay=replay, transaction=transaction,
                            capture="third")
        assert report["ok"], report["checks"]
        assert json.loads((target / report["report"]).read_bytes()) == report
        assert report["edit"] == preview and report["sceneRevision"]
        assert report["replay"] == {"file":replay,"commands":json.loads((target / replay).read_bytes())}
        diagnostics = {index: step["diagnostic"] for index, step in enumerate(report["steps"])
                       if "diagnostic" in step}
        assert probe == diagnostics[1] == diagnostics[2]
        assert probe["distance"] < 1.85 and probe["clearance"] < 0.89 and probe["tick"] == 0
        assert diagnostics[3]["requirements"]["spawn"]["dueTick"] is None
        assert diagnostics[6]["requirements"]["spawn"]["dueTick"] == 312
        assert diagnostics[8]["tick"] == 311 and not diagnostics[8]["object"]["exists"]
        assert diagnostics[10]["tick"] == 312 and diagnostics[10]["object"]["spawnTick"] == 312
        assert agent.tool("read_state") == report["state"]
        assert report["capture"]["status"] == ("saved" if video == "ON" else "unavailable")
        if video == "ON":
            assert (target / report["capture"]["file"]).read_bytes()[:2] == b"BM"
        cli = subprocess.run([studio,"simulate",str(target / scene),str(target / replay)],
                             capture_output=True,text=True,timeout=15)
        assert cli.returncode == 0 and json.loads(cli.stdout)["steps"] == report["steps"]
        invalid = target / "diagnostic-failure.json"
        invalid.write_text('[{"op":"inspect","target":"blocked_item","expectReason":"ready"}]')
        failed = agent.tool("studio_play", scene=scene, replay=invalid.name, transaction=transaction)
        assert failed["ok"] is False and json.loads((target / failed["report"]).read_bytes()) == failed
        (target / "scene-authored.json").write_bytes((target / scene).read_bytes())
        agent.tool("revert", transaction=transaction)
        assert (target / scene).read_bytes() == original
        agent.tool("studio_play", error="transaction is not applied", scene=scene, replay=replay,
                   transaction=transaction)
    (target / "diagnostics-report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    (target / "mcp-transcript.json").write_text(json.dumps(transcript, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:])

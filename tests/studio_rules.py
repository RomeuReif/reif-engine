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


if __name__ == "__main__":
    main(*sys.argv[1:])

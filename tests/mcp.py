"""Run the gate acceptance as a real MCP stdio client."""
import json
import shutil
import subprocess
import sys
from pathlib import Path


def main(executable, sample, evidence, video):
    sample, evidence = Path(sample), Path(evidence)
    if evidence.exists():
        shutil.rmtree(evidence)
    evidence.mkdir(parents=True)
    project = evidence / "project"
    shutil.copytree(sample, project)
    scene = project / "scene.json"
    original = scene.read_bytes()
    transcript = []
    process = subprocess.Popen(
        [executable, str(project)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        text=True, encoding="utf-8",
    )

    def exchange(method, params=None, notification=False):
        message = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            message["params"] = params
        if not notification:
            message["id"] = len(transcript) + 1
        process.stdin.write(json.dumps(message) + "\n")
        process.stdin.flush()
        entry = {"request": message}
        transcript.append(entry)
        if notification:
            return None
        response = json.loads(process.stdout.readline())
        assert response["id"] == message["id"], response
        entry["response"] = response
        return response["result"]

    def tool(name, error=None, **arguments):
        result = exchange("tools/call", {"name": name, "arguments": arguments})
        if error is not None:
            assert result["isError"] and error in result["content"][0]["text"], result
        else:
            assert not result.get("isError"), result
            return result["structuredContent"]["data"]

    try:
        assert exchange("initialize", {
            "protocolVersion": "2025-11-25", "capabilities": {},
            "clientInfo": {"name": "reif-acceptance", "version": "1"},
        })["protocolVersion"] == "2025-11-25"
        exchange("notifications/initialized", notification=True)
        assert len(exchange("tools/list")["tools"]) >= 10
        tool("read_scene", error="outside workspace", scene="../scene.json")
        baseline = tool("execute_replay", scene="scene.json", replay="replay-base.json")
        assert baseline["replay"]["ok"] and baseline["state"]["extracted"]
        pending = tool("edit_entity", scene="scene.json", entity="extraction.radio",
                       field="extractionCost", value=2)
        assert scene.read_bytes() == original
        scene.write_bytes(original + b" ")
        tool("apply_diff", error="revision conflict", transaction=pending["transaction"])
        scene.write_bytes(original)
        preview = tool("preview_diff", scene="scene.json", diff=pending["diff"])
        transaction = preview["transaction"]
        applied = tool("apply_diff", transaction=transaction)
        assert (project / applied["backup"]).read_bytes() == original
        assert tool("read_scene", scene="scene.json")["survival"]["rules"]["extractionCost"] == 2
        denied = tool("execute_replay", scene="scene.json", replay="replay-cost-2-denied.json")
        assert denied["replay"]["ok"] and denied["state"]["supply"] == 1
        assert not denied["state"]["extracted"]
        failed = tool("validate_report", transaction=transaction, replay="replay-base.json")
        assert failed["tests"]["replayAssertions"] == "failed"
        result = tool("validate_report", transaction=transaction, replay="replay-cost-2.json")
        assert result["tests"]["replayAssertions"] == "passed" and result["state"]["extracted"]
        assert result["state"]["supply"] == 0
        assert tool("read_state") == result["state"]
        assert any("events" in entry for entry in tool("list_logs"))
        capture = result["capture"]
        if video == "ON":
            frame = (project / capture["path"]).read_bytes()
            assert frame[:2] == b"BM" and len(frame) > 1024
            (evidence / "gate-two-crystals.bmp").write_bytes(frame)
            assert tool("capture_screen", scene="scene.json", replay="replay-cost-2.json")["capture"]["status"] == "saved"
        else:
            assert capture["status"] == "unavailable"
        after = scene.read_bytes()
        scene.write_bytes(after + b" ")
        tool("revert", error="revision conflict", transaction=transaction)
        scene.write_bytes(after)
        tool("revert", transaction=transaction)
        assert scene.read_bytes() == original
        (evidence / "validation.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    finally:
        process.stdin.close()
        process.wait(timeout=5)
        (evidence / "transcript.json").write_text(json.dumps(transcript, indent=2) + "\n", encoding="utf-8")
    assert process.returncode == 0


if __name__ == "__main__":
    main(*sys.argv[1:])

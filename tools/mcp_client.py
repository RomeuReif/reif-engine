"""Small stdio MCP driver used by repeatable engine acceptance missions."""
import json
import subprocess


class Client:
    def __init__(self, binary, workspace, transcript):
        self.process = subprocess.Popen([str(binary), str(workspace)], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, encoding="utf-8")
        self.transcript = transcript

    def __enter__(self):
        self.exchange("initialize", {"protocolVersion": "2025-11-25", "capabilities": {},
                                     "clientInfo": {"name": "reif-mission", "version": "1"}})
        self.exchange("notifications/initialized", notification=True)
        return self

    def __exit__(self, *exc):
        self.process.stdin.close()
        try:
            self.process.wait(timeout=5)
        finally:
            if self.process.poll() is None:
                self.process.kill()
                self.process.wait()
            self.process.stdout.close()

    def exchange(self, method, params=None, notification=False):
        request = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            request["params"] = params
        if not notification:
            request["id"] = len(self.transcript) + 1
        entry = {"request": request}
        self.transcript.append(entry)
        self.process.stdin.write(json.dumps(request) + "\n")
        self.process.stdin.flush()
        if notification:
            return None
        reply = json.loads(self.process.stdout.readline())
        assert reply["id"] == request["id"], reply
        entry["response"] = reply
        return reply["result"]

    def tool(self, name, error=None, **args):
        result = self.exchange("tools/call", {"name": name, "arguments": args})
        if error is not None:
            assert result.get("isError") and error in result["content"][0]["text"], result
            return result
        assert not result.get("isError"), result
        return result["structuredContent"]["data"]

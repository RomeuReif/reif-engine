"""Exercise a real dedicated server and two World clients using JSON-lines replay."""
import json
import os
import queue
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path


class Process:
    def __init__(self, args, env):
        self.proc = subprocess.Popen([str(arg) for arg in args], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, text=True, encoding="utf-8", env=env)
        self.lines = queue.Queue()
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        for line in self.proc.stdout:
            self.lines.put(line)
        self.lines.put(None)

    def receive(self):
        line = self.lines.get(timeout=8)
        assert line is not None, f"process exited before replying: {self.proc.args}"
        return json.loads(line)

    def send(self, cmd):
        self.proc.stdin.write(json.dumps(cmd) + "\n")
        self.proc.stdin.flush()

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait(timeout=5)
        self.reader.join(timeout=1)
        self.proc.stdin.close()
        self.proc.stdout.close()


def main(dedicated, world, manifest, script, evidence, backend):
    evidence, manifest = Path(evidence).resolve(), Path(manifest).resolve()
    evidence.mkdir(parents=True, exist_ok=True)
    config = json.loads(Path(script).read_text(encoding="utf-8"))
    assert config["schemaVersion"] == 1
    player_names = config["players"]
    loot, base = config["lootId"], config["baseId"]
    env = os.environ.copy()
    env.setdefault("SDL_VIDEODRIVER", "offscreen")
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    transcript = []
    save = evidence / "world-save.json"
    save.unlink(missing_ok=True)
    (evidence / "validation.json").unlink(missing_ok=True)
    for frame in evidence.glob("*.bmp"):
        frame.unlink()
    server = None
    peers = {}

    def start():
        nonlocal server
        server = Process([dedicated, "server", port, save, "local-test", "--world", manifest], env)
        record = server.receive()
        transcript.append({"server": "start", "reply": record})
        assert record["ok"], record

    def connect(name):
        peer = Process([world, "net-replay", manifest, "127.0.0.1", port, name], env)
        peers[name] = peer
        result = peer.receive()
        transcript.append({"player": name, "request": {"op": "connect"}, "reply": result})
        assert result["ok"], result
        return result["state"]

    def receive(name, cmd):
        reply = peers[name].receive()
        transcript.append({"player": name, "request": cmd, "reply": reply})
        return reply

    def command(name, op, **fields):
        cmd = {"op": op, **fields}
        peers[name].send(cmd)
        return receive(name, cmd)

    def state(name):
        reply = command(name, "state")
        assert reply["ok"], reply
        return reply["state"]

    def capture(name, checkpoint, expect_loot, expect_wall):
        if backend == "none":
            return
        assert checkpoint in config["checkpoints"]
        image = evidence / f"{checkpoint}-{name}.bmp"
        reply = command(name, "capture", output=str(image), backend=backend)
        assert reply["ok"], reply
        assert image.read_bytes()[:2] == b"BM" and image.stat().st_size > 100_000
        stats = reply["render"]
        rendered = stats["visibleNetwork" if backend == "gpu" else "submittedNetwork"]
        other = next(p for p in player_names if p != name)
        assert "avatar/" + other in rendered, rendered
        assert ("loot/" + loot in rendered) == expect_loot, rendered
        assert ("base/" + base + "/wall" in rendered) == expect_wall, rendered

    def stop_clients():
        for peer in peers.values():
            peer.stop()
        peers.clear()

    try:
        start()
        starts = {name: connect(name)["players"][name]["position"] for name in player_names}
        for name in player_names:
            assert set(state(name)["multiplayer"]["online"]) == set(player_names)
        assert starts[player_names[0]] != starts[player_names[1]]

        bad = command(player_names[0], "input", axes=[55, -1])
        assert not bad["ok"] and "axes outside" in bad["error"], bad
        assert state(player_names[0])["players"][player_names[0]]["position"] == starts[player_names[0]]
        early_build = command(player_names[1], "build")
        assert not early_build["ok"] and early_build["error"] == "requires one supply", early_build

        # Send intent to the server until both avatars move through the same playable terrain.
        until = time.monotonic() + 5
        reached = set()
        while len(reached) < len(player_names) and time.monotonic() < until:
            for name in player_names:
                if name in reached:
                    continue
                reply = command(name, "input", axes=config["move"][name])
                assert reply["ok"], reply
                progress = starts[name][1] - reply["state"]["players"][name]["position"][1]
                if progress >= config["minimumProgress"]:
                    reached.add(name)
                    assert command(name, "input", axes=[0, 0])["ok"]
            time.sleep(.04)
        assert len(reached) == len(player_names), reached
        for name in player_names:
            snapshot = state(name)
            assert snapshot["items"][loot]["available"]
            for player in player_names:
                assert starts[player][1] - snapshot["players"][player]["position"][1] >= config["minimumProgress"]
            capture(name, "before", True, False)

        # Submit both actions before accepting either response.
        claim = {"op": "collect"}
        for name in player_names:
            peers[name].send(claim)
        claims = {name: receive(name, claim) for name in player_names}
        winners = [name for name, reply in claims.items() if reply["ok"]]
        assert len(winners) == 1, claims
        winner = winners[0]
        loser = next(name for name in player_names if name != winner)
        assert claims[loser]["error"] == "loot unavailable", claims
        settled = [state(name) for name in player_names]
        assert settled[0]["players"] == settled[1]["players"]
        assert all(not replica["items"][loot]["available"] for replica in settled)
        assert settled[0]["players"][winner]["inventory"]["supply"] == 1
        assert settled[0]["players"][loser]["inventory"] == {}
        capture(loser, "after-collect", False, False)
        if backend != "none":
            assert (evidence / f"before-{loser}.bmp").read_bytes() != (
                evidence / f"after-collect-{loser}.bmp").read_bytes()

        # Walk into build range through the same input path if the western avatar won.
        until = time.monotonic() + 5
        while state(winner)["players"][winner]["position"][0] < config["buildApproachX"]:
            assert time.monotonic() < until, "winner could not reach the base"
            assert command(winner, "input", axes=[1, 0])["ok"]
            time.sleep(.05)
        assert command(winner, "input", axes=[0, 0])["ok"]
        built = command(winner, "build")
        assert built["ok"], built
        persisted = state(loser)
        assert persisted["bases"][base]["level"] == 1
        assert persisted["bases"][base]["builtBy"] == winner
        assert persisted["players"][winner]["inventory"]["supply"] == 0
        denied = command(loser, "build")
        assert not denied["ok"] and denied["error"] == "base already fortified", denied
        capture(loser, "after-build", False, True)

        server.stop()
        transcript.append({"server": "killed"})
        stop_clients()
        start()
        for name in player_names:
            connect(name)
        for name in player_names:
            restored = state(name)
            for field in ("revision", "bases", "items", "players"):
                assert restored[field] == persisted[field], (field, restored, persisted)
            capture(name, "after-restart", False, True)

        # Re-enter the site after restart and verify the reconstructed wall stops movement.
        probe = player_names[1]
        wall = restored["bases"][base]["position"]
        deadline = time.monotonic() + 5
        while abs(state(probe)["players"][probe]["position"][0] - wall[0]) > .14:
            assert time.monotonic() < deadline, "could not reach wall lane"
            current = state(probe)["players"][probe]["position"][0]
            assert command(probe, "input", axes=[1 if current < wall[0] else -1, 0])["ok"]
            time.sleep(.05)
        assert command(probe, "input", axes=[0, 0])["ok"]
        for _ in range(20):
            assert command(probe, "input", axes=[0, -1])["ok"]
            time.sleep(.05)
        assert command(probe, "input", axes=[0, 0])["ok"]
        blocked_z = state(probe)["players"][probe]["position"][1]
        gap = blocked_z - wall[1]
        assert .35 <= gap <= .55, (blocked_z, wall)

        summary = {"ok": True, "winner": winner, "observer": loser, "serverRestarted": True,
                   "map": persisted["map"], "savedRevision": persisted["revision"],
                   "base": restored["bases"][base], "loot": restored["items"][loot],
                   "players": restored["players"], "backend": backend,
                   "wallCollisionAfterRestart": {"player": probe, "gapMeters": gap},
                   "captures": sorted(path.name for path in evidence.glob("*.bmp")) if backend != "none" else []}
        (evidence / "validation.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(summary))
    finally:
        stop_clients()
        if server:
            server.stop()
        (evidence / "transcript.json").write_text(json.dumps(transcript, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:])

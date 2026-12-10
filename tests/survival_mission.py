"""Run two independent deterministic policies against the 3D dedicated server."""
import concurrent.futures
import json
import os
import shutil
import socket
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from mcp_client import Client
from multiplayer import Process


def write(path, payload):
    path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")


class Agent:
    def __init__(self, process):
        self.process = process
        self.log = [{"reply": process.receive()}]
        assert self.log[0]["reply"]["ok"], self.log

    def call(self, op, okay=True, **params):
        request = {"op": op, **params}
        self.process.send(request)
        reply = self.process.receive()
        self.log.append({"request": request, "reply": reply})
        if okay:
            assert reply["ok"], reply
        return reply

    def state(self):
        return self.call("state")["state"]

    def wait(self, condition, seconds=12):
        until = time.monotonic() + seconds
        while time.monotonic() < until:
            state = self.state()
            if condition(state):
                return state
            time.sleep(.065)
        raise AssertionError({"state": state, "reason": "condition timed out"})

    def move(self, player, waypoint, accept_dead=False):
        until = time.monotonic() + 8
        while time.monotonic() < until:
            actor = self.state()["players"][player]
            if actor["health"] == 0 and accept_dead:
                return
            x, z = (wanted-real for wanted, real in zip(waypoint, actor["position"]))
            length = (x*x+z*z)**.5
            if length < .18:
                self.call("input", axes=[0, 0])
                return
            self.call("input", axes=[x/length, z/length])
            time.sleep(.048)
        raise AssertionError({"actor": actor, "waypoint": waypoint})


def mission(server_binary, client_binary, mcp, world, script, evidence, backend):
    evidence = Path(evidence).resolve()
    evidence.mkdir(parents=True, exist_ok=True)
    for path in evidence.glob("*.bmp"):
        path.unlink()
    for filename in ("world-save.json", "before-restart.json", "validation.json"):
        (evidence / filename).unlink(missing_ok=True)
    config = json.loads(Path(script).read_text(encoding="utf-8"))
    name, watcher = config["player"], config["observer"]
    save = evidence / "world-save.json"
    env = {**os.environ, "SDL_VIDEODRIVER": "offscreen"}
    with socket.socket() as bound:
        bound.bind(("127.0.0.1", 0))
        port = bound.getsockname()[1]

    sessions = {}
    logs, mcp_log = {}, []
    dedicated = None

    def start():
        child = Process([server_binary, "server", port, save, "local-test", "--world", world], env)
        try:
            ready = child.receive()
            assert ready["ok"], ready
        except BaseException:
            child.stop()
            raise
        return child

    def connect(player):
        process = Process([client_binary, "net-replay", world, "127.0.0.1", port, player], env)
        try:
            peer = Agent(process)
        except BaseException:
            process.stop()
            raise
        sessions[player] = peer
        logs.setdefault(player, []).append(peer.log)
        return peer

    def capture(agent, tag):
        if backend == "none":
            return []
        image = evidence / f"{tag}.bmp"
        reply = agent.call("capture", output=str(image), backend=backend)
        assert image.read_bytes()[:2] == b"BM"
        return reply["render"]

    def survivor(agent):
        agent.move(name, config["lootWaypoint"])
        agent.call("collect", item=config["playerLoot"])
        agent.call("stash", direction="deposit", item="supply")
        agent.wait(lambda state: state["players"][name]["hunger"] < 100 and state["players"][name]["thirst"] < 100)
        agent.move(name, config["infectedWaypoint"], accept_dead=True)
        agent.wait(lambda state: state["players"][name]["health"] == 0)
        denied = agent.call("collect", item=config["playerLoot"], okay=False)
        assert not denied["ok"], denied
        frame=capture(agent, "02-corpo-e-infectado")
        if backend == "gpu":
            assert "corpse/" + name + ".1" in frame["visibleNetwork"] and not frame["localAvatarDrawn"], frame
        agent.wait(lambda state: state["survival"]["tick"] >= state["players"][name]["respawnAtTick"])
        agent.call("respawn")
        assert agent.state()["players"][name]["life"] == 2

    def observer(agent):
        a = agent.wait(lambda state: not state["items"][config["playerLoot"]]["available"])
        assert a["players"][watcher]["health"] > 0
        capture(agent, "01-loot-replicado")
        agent.call("collect", item=config["observerLoot"])
        before = agent.wait(lambda state: state["players"][watcher]["hunger"] < 100)
        fed = agent.call("consume", item="food")["state"]
        assert fed["players"][watcher]["hunger"] > before["players"][watcher]["hunger"]
        done = agent.wait(lambda state: state["players"][name]["life"] == 2)
        assert done["bodies"][name+".1"]["owner"] == name
        assert done["survival"]["stash"]["items"][name]["supply"] == 1

    def stop_clients():
        for peer in sessions.values():
            peer.process.stop()
        sessions.clear()

    try:
        dedicated = start()
        a, b = connect(name), connect(watcher)
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as agents:
            tasks = [agents.submit(survivor, a), agents.submit(observer, b)]
            for task in tasks:
                task.result()
        dedicated.stop()
        dedicated = None
        stop_clients()
        shutil.copyfile(save, evidence / "before-restart.json")
        dedicated = start()
        with Client(mcp, evidence, mcp_log) as verifier:
            verdict = verifier.tool("survival_validate_save", save=save.name, before="before-restart.json",
                                    player=name, observer=watcher)
        assert verdict["ok"], verdict["checks"]
        a, b = connect(name), connect(watcher)
        for peer in (a, b):
            restored = peer.state()
            assert restored["players"][name]["life"] == 2
            assert restored["survival"]["stash"]["items"][name]["supply"] == 1
            assert restored["bodies"][name+".1"]["owner"] == name
            assert not restored["items"][config["playerLoot"]]["available"]
        capture(b, "03-stash-e-corpo-restaurados")
        write(evidence / "validation.json", verdict)
        return verdict
    finally:
        if dedicated:
            dedicated.stop()
        stop_clients()
        write(evidence / "agent-transcripts.json", logs)
        write(evidence / "mcp-validation-transcript.json", mcp_log)


if __name__ == "__main__":
    result = mission(*sys.argv[1:])
    print(json.dumps({"ok": result["ok"], "checks": result["checks"]}))

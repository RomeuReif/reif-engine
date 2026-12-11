"""Replay the authored quest on a live server, with two clients and a forced restart."""
import json
import os
import shutil
import socket
import sys
import time
from pathlib import Path

from survival_mission import Agent, Client, Process, write


def mission(server_binary, client_binary, mcp, world, script, output, backend):
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    for pattern in ("*.bmp", "world-save.json", "before-restart.json", "invalid-save.json", "validation.json"):
        for file in output.glob(pattern):
            file.unlink()
    config = json.loads(Path(script).read_text(encoding="utf-8"))
    name, watcher = config["player"], config["observer"]
    save = output / "world-save.json"
    env = {**os.environ, "SDL_VIDEODRIVER": "offscreen"}
    with socket.socket() as bound:
        bound.bind(("127.0.0.1", 0))
        port = bound.getsockname()[1]
    server = None
    clients = {}
    logs, mcp_log, checks = {}, [], {}

    def start():
        child = Process([server_binary,"server",port,save,"local-test","--world",world], env)
        try:
            assert child.receive()["ok"]
        except BaseException:
            child.stop()
            raise
        return child

    def connect(player):
        client = Process([client_binary,"net-replay",world,"127.0.0.1",port,player], env)
        try:
            agent = Agent(client)
        except BaseException:
            client.stop()
            raise
        clients[player] = client
        logs.setdefault(player, []).append(agent.log)
        return agent

    def stop():
        if server:
            server.stop()
        for child in clients.values():
            child.stop()
        clients.clear()

    def action(agent, target, event):
        reply = agent.call("quest", target=target)
        assert reply["event"] == event, reply
        return reply["state"]

    def denied(agent, target, reason):
        reply = agent.call("quest", okay=False, target=target)
        assert not reply["ok"] and reply["error"] == reason, reply

    def capture(agent, label, gate_open):
        if backend == "none":
            return
        file = output / f"{label}.bmp"
        result = agent.call("capture",output=str(file),backend=backend)
        assert file.read_bytes()[:2] == b"BM"
        assert result["state"]["quest"]["gate"]["open"] == gate_open
        if backend == "gpu" and not gate_open:
            assert "quest/gate" in result["render"]["visibleNetwork"], result["render"]

    try:
        server = start()
        actor, observer = connect(name), connect(watcher)
        with Client(mcp, output, mcp_log) as verifier:
            def checkpoint(label, status, before=None):
                args = {"save":save.name,"player":name,"expectedState":status}
                if before:
                    args["before"] = before
                report = verifier.tool("quest_validate_save", **args)
                checks[label] = report
                assert report["ok"], report

            checkpoint("00-not-started","not_started")
            denied(actor, "reward", "quest target is out of reach")
            actor.move(name,config["giverApproach"])
            action(actor,"npc","quest_started")
            denied(actor,"npc","more targets required")
            checkpoint("01-zero-targets","in_progress")
            assert checks["01-zero-targets"]["progress"]["defeated"] == []

            for index,(target,waypoint) in enumerate(zip(config["targets"],config["targetApproaches"])):
                actor.move(name,waypoint)
                action(actor,target,"target_defeated")
                denied(actor,target,"target already defeated")
                state = observer.state()["quest"]["players"]
                assert len(state[name]["defeated"]) == index+1
                assert state[watcher]["defeated"] == []
                if index == 0:
                    actor.move(name,config["giverApproach"])
                    denied(actor,"npc","more targets required")
                    checkpoint("02-one-target","in_progress")
            checkpoint("03-two-targets","ready")
            assert not checks["03-two-targets"]["inventory"].get("quest_key")

            observer.move(watcher,config["gateApproach"])
            denied(observer,"gate","quest key required")
            for _ in range(12):
                observer.call("input",axes=[0,-1])
                time.sleep(.052)
            observer.call("input",axes=[0,0])
            blocked = observer.state()["players"][watcher]["position"]
            assert blocked[1] > -2.3, blocked
            capture(observer,"01-closed-gate",False)

            actor.move(name,config["giverApproach"])
            action(actor,"npc","key_delivered")
            action(actor,"npc","key_already_delivered")
            checkpoint("04-key","ready")
            assert checks["04-key"]["inventory"]["quest_key"] == 1
            actor.move(name,config["gateApproach"])
            action(actor,"gate","gate_opened")
            assert observer.state()["quest"]["gate"]["open"]
            actor.move(name,config["rewardApproach"])
            action(actor,"reward","quest_completed")
            action(actor,"reward","reward_already_taken")
            checkpoint("05-completed","completed")
            assert checks["05-completed"]["inventory"] == {"quest_key":1,"quest_reward":1}
            capture(observer,"02-open-gate",True)
            observer.move(watcher,config["rewardApproach"])
            denied(observer,"reward","quest reward unavailable")

            stop()
            server = None
            shutil.copyfile(save,output/"before-restart.json")
            server = start()
            checkpoint("06-after-restart","completed","before-restart.json")
            altered = json.loads(save.read_bytes())
            altered["players"][name]["inventory"].pop("quest_reward")
            write(output/"invalid-save.json",altered)
            invalid = verifier.tool("quest_validate_save",save="invalid-save.json",
                                    before="before-restart.json",player=name,expectedState="completed")
            assert not invalid["ok"] and not invalid["checks"]["rewardMatchesProgress"]
            assert not invalid["checks"]["restartPreserved"]
            actor, observer = connect(name), connect(watcher)
            for agent in (actor,observer):
                state=agent.state()
                assert state["quest"]["players"][name]["quest_state"] == "completed"
                assert state["quest"]["gate"]["open"]
                assert state["players"][name]["inventory"] == {"quest_key":1,"quest_reward":1}
            assert observer.state()["quest"]["players"][watcher]["quest_state"] == "not_started"
            capture(observer,"03-after-restart",True)
        write(output/"validation.json",{"ok":True,"checkpoints":checks,"collisionBeforeOpen":blocked})
    finally:
        stop()
        write(output/"network-transcript.json",logs)
        write(output/"mcp-transcript.json",mcp_log)


if __name__ == "__main__":
    mission(*sys.argv[1:])

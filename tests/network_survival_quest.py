"""Verify quest inventory across an infected death and two abrupt restarts."""
import json
import os
import shutil
import socket
import sys
from pathlib import Path

from survival_mission import Agent, Client, Process, write


def exercise(server_binary, client_binary, mcp, world, script, output, backend):
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    for pattern in ("*.bmp", "*save*.json", "before-*.json", "validation.json"):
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
    network, mcp_log, checkpoints = {}, [], {}

    def start():
        nonlocal server
        server = Process([server_binary,"server",port,save,"local-test","--world",world], env)
        reply = server.receive()
        assert reply["ok"], reply

    def connect(player):
        child = Process([client_binary,"net-replay",world,"127.0.0.1",port,player], env)
        clients[player] = child
        agent = Agent(child)
        network.setdefault(player, []).append(agent.log)
        return agent

    def stop():
        nonlocal server
        if server:
            server.stop()
            server = None
        for child in clients.values():
            child.stop()
        clients.clear()

    def checkpoint(verifier, label, status, **options):
        result = verifier.tool("quest_validate_save",save=save.name,player=name,expectedState=status,**options)
        checkpoints[label] = result
        assert result["ok"], result
        return result

    def action(agent, target, event):
        response = agent.call("quest",target=target)
        assert response["event"] == event, response
        return response["state"]

    def capture(agent, label):
        if backend == "none":
            return
        image = output / f"{label}.bmp"
        agent.call("capture",output=str(image),backend=backend)
        assert image.read_bytes()[:2] == b"BM"

    try:
        start()
        actor, observer = connect(name), connect(watcher)
        with Client(mcp, output, mcp_log) as verifier:
            actor.move(name,config["giverApproach"])
            action(actor,"npc","quest_started")
            actor.move(name,config["supplyApproach"])
            actor.call("collect",item="loot.0")
            actor.call("collect",item="loot.food")
            actor.call("stash",direction="deposit",item="food")
            for target,waypoint in zip(config["targets"],config["targetApproaches"]):
                actor.move(name,waypoint)
                action(actor,target,"target_defeated")
            actor.move(name,config["giverApproach"])
            action(actor,"npc","key_delivered")
            ready = checkpoint(verifier,"key-issued","ready")
            assert ready["inventory"]["quest_key"] == ready["inventory"]["supply"] == 1

            actor.move(name,config["infectedApproach"],accept_dead=True)
            dead = actor.wait(lambda value:value["players"][name]["health"] == 0)
            assert any(
                event["type"]=="death" and event["player"]==name and event["details"]["cause"]=="infected"
                for event in dead["survival"]["events"]
            )
            assert dead["players"][name]["inventory"] == {"quest_key":1}
            assert dead["bodies"][name+".1"]["inventory"].get("supply") == 1
            assert "quest_key" not in dead["bodies"][name+".1"]["inventory"]
            assert observer.state()["quest"]["players"][name]["quest_state"] == "ready"
            denied = actor.call("quest",okay=False,target="gate")
            assert not denied["ok"] and denied["error"] == "player is dead"
            capture(actor,"01-death-key-bound")

            stop()
            shutil.copyfile(save,output/"before-dead-restart.json")
            start()
            checkpoint(verifier,"ready-survived-restart","ready",before="before-dead-restart.json")
            actor, observer = connect(name), connect(watcher)
            state = actor.wait(lambda value:value["survival"]["tick"] >= value["players"][name]["respawnAtTick"])
            assert state["players"][name]["health"] == 0
            respawn = actor.call("respawn")["state"]
            assert respawn["players"][name]["life"] == 2
            assert respawn["players"][name]["inventory"] == {"quest_key":1}
            assert respawn["survival"]["stash"]["items"][name]["food"] == 1
            checkpoint(verifier,"respawn-kept-key","ready",expectedLife=2)

            actor.move(name,config["gateApproach"])
            action(actor,"gate","gate_opened")
            actor.move(name,config["rewardApproach"])
            action(actor,"reward","quest_completed")
            action(actor,"reward","reward_already_taken")
            assert observer.state()["quest"]["gate"]["open"]
            assert observer.state()["quest"]["players"][watcher]["quest_state"] == "not_started"
            capture(actor,"02-quest-complete")
            stop()
            shutil.copyfile(save,output/"before-complete-restart.json")
            start()
            final = checkpoint(verifier,"completed-survived-restart","completed",
                               before="before-complete-restart.json",expectedLife=2)
            assert final["inventory"] == {"quest_key":1,"quest_reward":1}
        write(output/"validation.json",{"ok":True,"checkpoints":checkpoints})
    finally:
        stop()
        write(output/"network-transcript.json",network)
        write(output/"mcp-transcript.json",mcp_log)


if __name__ == "__main__":
    exercise(*sys.argv[1:])

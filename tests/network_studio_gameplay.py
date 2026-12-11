"""Publish Studio rules via MCP, then validate the original assets on a dedicated server."""
import json
import os
import shutil
import socket
import sys
import time
from pathlib import Path

from survival_mission import Agent, Client, Process, write


def exercise(server_binary, client_binary, mcp, source, output, backend):
    source, output = Path(source), Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    for name in ("samples","world-save.json","before-restart.json","before-scheduled-restart.json","validation.json"):
        path = output / name
        if path.is_dir():
            shutil.rmtree(path)
        else:
            path.unlink(missing_ok=True)
    for path in output.glob("*.bmp"):
        path.unlink()
    shutil.copytree(source / "outpost", output / "samples/outpost")
    shutil.copytree(source / "network", output / "samples/network")
    scene = "samples/outpost/scene.json"
    world = output / "samples/network/studio-gameplay.world.json"
    config = json.loads((world.parent / "studio-gameplay.replay.json").read_bytes())
    patch = json.loads((world.parent / "studio-gameplay.operations.json").read_bytes())
    player, watcher = config["player"], config["observer"]
    save = output / "world-save.json"
    env = {**os.environ, "SDL_VIDEODRIVER":"offscreen"}
    with socket.socket() as reserved:
        reserved.bind(("127.0.0.1",0))
        port = reserved.getsockname()[1]

    processes, logs, trace, events = {}, {}, [], []
    server = None

    def start():
        nonlocal server
        server = Process([server_binary,"server",port,save,"local-test","--world",world],env)
        response = server.receive()
        assert response["ok"], response

    def connect(name):
        process = Process([client_binary,"net-replay",world,"127.0.0.1",port,name],env)
        processes[name] = process
        agent = Agent(process)
        logs.setdefault(name,[]).append(agent.log)
        return agent

    def stop():
        nonlocal server
        if server:
            server.stop()
            server = None
        for process in processes.values():
            process.stop()
        processes.clear()

    def act(agent, target, expected):
        response = agent.call("studio_use",target=target)
        assert response["event"] == expected and response["diagnostic"]["reason"] == "ready", response
        events.append(expected)
        return response["state"]

    def deny(agent, target, expected, reason):
        response = agent.call("studio_use",target=target,okay=False)
        assert not response["ok"] and response["event"] == expected, response
        diagnostic = response["diagnostic"]
        assert diagnostic["reason"] == reason and not diagnostic["available"], response
        assert diagnostic["tick"] == response["state"]["studio"]["tick"]
        return diagnostic

    def capture(agent,label):
        if backend=="none":
            return
        image=output/f"{label}.bmp"
        agent.call("capture",output=str(image),backend=backend)
        assert image.read_bytes()[:2]==b"BM"

    try:
        with Client(mcp,output,trace) as author:
            preview=author.tool("studio_preview",scene=scene,operations=patch)
            author.tool("apply_diff",transaction=preview["transaction"])
            listing=author.tool("studio_inspect",scene=scene)
            assert listing["scene"]["ok"], listing
            start()
            alice,bob=connect(player),connect(watcher)
            bob.move(watcher,config["gateApproach"])
            gate = deny(bob,"service_gate","requires_item","requires_item")
            assert gate["requirements"]["item"] == {"id":"service_key","owned":0}
            deny(bob,"radio","requires_item","requires_item")
            for _ in range(10):
                bob.call("input",axes=[0,-1])
                time.sleep(.053)
            bob.call("input",axes=[0,0])
            blocked=bob.state()["players"][watcher]["position"][1]
            assert blocked > -2.1, blocked
            bob.move(watcher,config["gateApproach"])
            capture(bob,"01-closed-gate")

            act(alice,"service_key","item_collected")
            assert not bob.state()["studio"]["objects"]["service_key"]["visible"]
            alice.move(player,config["gateApproach"])
            act(alice,"service_gate","door_opened")
            assert bob.state()["studio"]["objects"]["service_gate"]["state"]=="open"
            alice.move(player,config["guardApproach"])
            deny(alice,"field_drop","target_unavailable","drop_pending")
            death=act(alice,"guard","npc_defeated")["studio"]["objects"]
            assert death["field_drop"]["state"]=="scheduled"
            assert not death["field_drop"]["visible"]
            stop()
            shutil.copyfile(save,output/"before-scheduled-restart.json")
            start()
            pending=author.tool("studio_validate_save",save=save.name,before="before-scheduled-restart.json",checks=[
                {"path":"/studioCheckpoint/objects/guard/npc/deathTick","equals":death["guard"]["deathTick"]},
                {"path":"/studioCheckpoint/objects/field_drop/spawnTick","equals":-1}])
            assert pending["ok"] and pending["restartPreserved"], pending
            alice,bob=connect(player),connect(watcher)
            dropped=bob.wait(lambda value:value["studio"]["objects"]["field_drop"]["exists"])["studio"]["objects"]
            assert dropped["field_drop"]["spawnTick"]-death["guard"]["deathTick"]==config["dropDelayTicks"]
            assert dropped["field_drop"]["position"]==death["guard"]["position"]
            capture(alice,"02-drop-spawned")
            act(alice,"field_drop","item_collected")
            assert not bob.state()["studio"]["objects"]["field_drop"]["visible"]
            deny(alice,"field_drop","target_unavailable","already_collected")
            act(alice,"radio","mission_completed")

            assert events==config["expectedEvents"]
            stop()
            shutil.copyfile(save,output/"before-restart.json")
            start()
            verdict=author.tool("studio_validate_save",save=save.name,before="before-restart.json",checks=[
                {"path":"/studioCheckpoint/objects/service_gate/opened","equals":True},
                {"path":"/studioCheckpoint/objects/guard/npc/health","equals":0},
                {"path":"/studioCheckpoint/objects/field_drop/collected","equals":True},
                {"path":"/studioCheckpoint/objects/radio/opened","equals":True},
                {"path":"/players/alice/inventory/service_key","equals":1},
                {"path":"/players/alice/inventory/field_supply","equals":1}])
            assert verdict["ok"] and verdict["restartPreserved"], verdict
            alice,bob=connect(player),connect(watcher)
            for agent in (alice,bob):
                state=agent.state()
                assert state["studio"]["objects"]["service_gate"]["state"]=="open"
                assert state["studio"]["objects"]["radio"]["state"]=="complete"
                assert state["players"][watcher]["inventory"]=={}
                assert not state["studio"]["objects"]["field_drop"]["visible"]
            capture(bob,"03-restart-open-gate")
            write(output/"validation.json",{"ok":True,"save":verdict,"pendingSave":pending,"events":events,
                                           "solidGateBlockedAtZ":blocked,"dropDelayTicks":config["dropDelayTicks"]})
    finally:
        stop()
        write(output/"mcp-transcript.json",trace)
        write(output/"network-transcript.json",logs)


if __name__=="__main__":
    exercise(*sys.argv[1:])

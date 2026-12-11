"""Drive the streamed world through two real clients and a forced restart."""
import concurrent.futures
import json
import math
import os
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

from survival_mission import Agent, Client, Process, write


def travel(agent, name, waypoint):
    until = time.monotonic() + 12
    while time.monotonic() < until:
        x, z = agent.state()["players"][name]["position"]
        dx, dz = waypoint[0]-x, waypoint[1]-z
        distance = math.hypot(dx, dz)
        if distance < .20:
            agent.call("input", axes=[0, 0])
            return
        scale = min(1, distance / .5) / distance
        agent.call("input", axes=[dx*scale, dz*scale], sprint=True)
        time.sleep(.07)
    raise AssertionError({"waypoint":waypoint,"position":[x,z]})


def exercise(server_binary, client_binary, mcp_binary, samples, output, backend):
    source, output = Path(samples).resolve(), Path(output).resolve()
    if output.exists():
        shutil.rmtree(output)
    for folder in ("network", "outpost", "expedition"):
        shutil.copytree(source / folder, output / "samples" / folder)
    world = output / "samples/network/streaming.world.json"
    replay = world.with_name("streaming.replay.json")
    config = json.loads(replay.read_bytes())
    primary, observer = config["players"]
    loot_id, base_id = config["loot"], config["base"]
    loot_key, wall_key = "loot/"+loot_id, "base/"+base_id+"/wall"
    save, before = output/"world-save.json", output/"before-restart.json"
    env = {**os.environ, "SDL_VIDEODRIVER":"offscreen"}
    with socket.socket() as bound:
        bound.bind(("127.0.0.1",0))
        port = bound.getsockname()[1]
    server, sessions = None, {}
    history, mcp_log, views, captures = [], [], {}, {}

    def start():
        nonlocal server
        server = Process([server_binary,"server",port,save,"local-test","--world",world],env)
        ready = server.receive()
        assert ready["ok"], ready
        history.append({"start":ready})

    def connect(name):
        process = Process([client_binary,"net-replay",world,"127.0.0.1",port,name],env)
        sessions[name] = process
        agent = Agent(process)
        history.append({"client":name,"commands":agent.log})
        return agent

    def stop():
        nonlocal server
        if server is not None:
            server.stop()
            server = None
        for process in sessions.values():
            process.stop()
        sessions.clear()

    def record(tag, agent):
        view = agent.call("view")
        stream = view["streaming"]
        assert stream["resident"] <= stream["budget"] < stream["catalog"], stream
        views[tag] = view
        return view

    def capture(tag, agent):
        if backend == "none":
            return
        image = output/f"{tag}.bmp"
        captures[tag] = agent.call("capture", output=str(image), backend=backend)["render"]
        assert image.read_bytes()[:2] == b"BM"

    try:
        start()
        alice, bob = connect(primary), connect(observer)
        bob.state()
        initial = record("01-origem", bob)
        assert loot_key in initial["replicas"] and "avatar/"+primary in initial["replicas"], initial
        capture("01-loot-disponivel", bob)

        alice.call("quest", target="npc")
        alice.call("collect", item=loot_id)
        observed = bob.state()
        assert not observed["items"][loot_id]["available"]
        assert loot_key not in record("02-coletado", bob)["replicas"]
        denied = bob.call("collect", item=loot_id, okay=False)
        assert not denied["ok"] and denied["error"] == "loot unavailable", denied
        alice.call("build")
        bob.state()
        assert wall_key in record("03-base-construida", bob)["replicas"]

        travel(alice, primary, config["surveyWaypoint"])
        separated = record("04-alice-distante", alice)
        assert config["remoteCell"] in separated["streaming"]["active"]
        assert config["originCell"] not in separated["streaming"]["active"]
        assert wall_key not in separated["replicas"] and "avatar/"+observer not in separated["replicas"], separated
        bob.state()
        assert "avatar/"+primary not in record("05-bob-na-origem", bob)["replicas"]
        capture("04-celula-remota", alice)

        alice.call("quest", target="infected.1")
        alice.call("quest", target="infected.2")
        travel(bob, observer, config["exitWaypoint"])
        travel(bob, observer, config["surveyWaypoint"])
        bob.state()
        together = record("06-dois-na-celula-remota", bob)
        assert config["originCell"] not in together["streaming"]["active"]
        assert "avatar/"+primary in together["replicas"]
        assert abs(together["position"][1]-together["replicas"]["avatar/"+primary][1]) < .20
        capture("06-clientes-reunidos", bob)

        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            return_legs = [pool.submit(travel, agent, player, config["returnWaypoint"])
                           for agent, player in ((alice,primary),(bob,observer))]
            for leg in return_legs:
                leg.result()
        back = bob.state()
        view = record("07-retorno", bob)
        assert config["originCell"] in view["streaming"]["active"] and view["streaming"]["unloaded"] > 0
        assert wall_key in view["replicas"] and loot_key not in view["replicas"]
        assert back["quest"]["players"][primary]["quest_state"] == "ready"
        server_stream = back["multiplayer"]["streaming"]
        assert 1 < server_stream["resident"] <= server_stream["budget"] < server_stream["catalog"]

        travel(alice, primary, [0.55,22.7])
        alice.call("quest", target="npc")
        travel(alice, primary, [-2.1,23.4])
        alice.call("quest", target="gate")
        travel(alice, primary, [-2.1,21.7])
        alice.call("quest", target="reward")
        capture("07-base-no-retorno", bob)

        stop()
        shutil.copyfile(save,before)
        start()
        alice, bob = connect(primary), connect(observer)
        restored = bob.state()
        assert restored["bases"][base_id]["level"] == 1
        assert restored["bases"][base_id]["builtBy"] == primary
        assert not restored["items"][loot_id]["available"]
        assert restored["players"][primary]["inventory"]["quest_reward"] == 1
        assert restored["quest"]["players"][primary]["quest_state"] == "completed"
        assert json.loads(before.read_bytes()) == json.loads(save.read_bytes())
        view = record("08-apos-reinicio", bob)
        assert wall_key in view["replicas"] and loot_key not in view["replicas"]
        capture("08-base-apos-reinicio", bob)

        with Client(mcp_binary,output,mcp_log) as mcp:
            validation = mcp.tool("quest_validate_save", save=save.name, before=before.name,
                                  player=primary, expectedState="completed")
        assert validation["ok"] and validation["checks"]["restartPreserved"], validation

        # A small edit to a distant cell invalidates the old client map.
        stop()
        start()
        far_cell = world.parent.parent/"expedition/cells/1_11.json"
        cell = json.loads(far_cell.read_bytes())
        cell["heights"][14] += 0.1
        write(far_cell,cell)
        wrong = subprocess.run([client_binary,"net-replay",str(world),"127.0.0.1",str(port),"wrong-map"],
                               env=env, capture_output=True, text=True, timeout=8)
        result = json.loads(wrong.stdout)
        assert wrong.returncode == 2 and not result["ok"] and "client world does not match" in result["error"], result
        history.append({"mapMismatch":result})
        write(output/"validation.json",{"ok":True,"views":views,"serverStreaming":server_stream,
                                        "captures":captures,"quest":validation,"mapMismatch":result})
    finally:
        stop()
        write(output/"network-transcript.json", history)
        write(output/"mcp-transcript.json", mcp_log)


if __name__ == "__main__":
    exercise(*sys.argv[1:])

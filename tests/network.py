import concurrent.futures
import json
import pathlib
import socket
import subprocess
import sys
import tempfile
import time

exe = pathlib.Path(sys.argv[1]).resolve()
result = {}


def run(port, *args, code=0):
    proc = subprocess.run([str(exe), "client", str(port), *args], capture_output=True,
                          text=True, timeout=5)
    assert proc.returncode == code, (args, proc.returncode, proc.stdout, proc.stderr)
    return json.loads(proc.stdout)


with tempfile.TemporaryDirectory() as work:
    root = pathlib.Path(work)
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]

    def start():
        proc = subprocess.Popen([str(exe), "server", str(port), str(root / "world.json"), "local-test"],
                                stdout=subprocess.PIPE, text=True)
        for _ in range(120):
            if proc.poll() is not None:
                raise AssertionError(proc.communicate())
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=.05):
                    return proc
            except OSError:
                time.sleep(.025)
        proc.kill()
        proc.wait(5)
        raise AssertionError("startup timeout")

    def stop(proc):
        if proc.poll() is None:
            try:
                event({"type": "shutdown"})
                proc.wait(5)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait(5)

    def event(value):
        file = root / "event.json"
        file.write_text(json.dumps(value))
        return run(port, "event", "local-test", str(file))

    server = start()
    try:
        duplicate = subprocess.run([str(exe), "server", str(port), str(root / "world.json"), "local-test"],
                                   text=True, capture_output=True, timeout=5)
        assert duplicate.returncode == 2 and "world save is locked" in duplicate.stdout
        a = run(port, "connect", "alice")["session"]
        b = run(port, "connect", "bob")["session"]
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            def pick(token):
                p = subprocess.run([str(exe), "client", str(port), "collect", token, "loot.0"],
                                   capture_output=True, text=True, timeout=5)
                return json.loads(p.stdout)["ok"]
            wins = list(pool.map(pick, (a, b)))
        assert wins.count(True) == 1
        owner = ("alice", "bob")[wins.index(True)]
        left = run(port, "state", a)["state"]
        right = run(port, "state", b)["state"]
        assert left == right and not left["items"]["loot.0"]["available"]
        event({"type": "weather", "value": "rain"})
        event({"type": "vehicle", "id": "truck", "value": 42})
        event({"type": "base", "id": "camp", "value": 69})
        event({"type": "damage", "player": owner, "amount": 100})
        before = run(port, "state", b)["state"]
        assert before["bodies"][owner]["inventory"] == {"supply": 1}
        result.update(winner=owner, replicated=left, saved=before)
    finally:
        server.kill()
        server.wait(5)

    server = start()
    try:
        run(port, "state", b, code=1)
        b = run(port, "connect", "bob")["session"]
        after = run(port, "state", b)["state"]
        assert after == before
        until = time.monotonic() + 7
        while not after["items"]["loot.0"]["available"] and time.monotonic() < until:
            time.sleep(.15)
            after = run(port, "state", b)["state"]
        assert after["items"]["loot.0"]["available"]
        assert after["weather"] == "rain" and after["vehicles"]["truck"]["fuel"] == 42
        assert after["bases"]["camp"]["integrity"] == 69 and after["players"][owner]["health"] == 0
        result.update(restored=True, forced_restart=True, after_respawn=after)
    finally:
        stop(server)
print(json.dumps(result, indent=2))

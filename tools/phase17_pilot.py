"""Run diagnostic attempts for the five frozen Phase 1.7 briefs against the existing engine."""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

from mcp_client import Client

REPO = Path(__file__).resolve().parents[1]
SCENE = "samples/outpost/scene.json"
WORLD = "samples/physics/outpost.world.json"
BRIEFS = {
    "01": "01-chave-no-caixa-forte.md",
    "02": "02-infectado-e-loot-condicionado.md",
    "03": "03-fogo-e-extintor.md",
    "07": "07-corpo-e-loot-temporizado.md",
    "09": "09-cadeia-de-missao-com-persistencia.md",
}


def write(path, payload):
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def run_text(args, output, timeout=120):
    result = subprocess.run([str(a) for a in args], cwd=REPO, capture_output=True,
                            text=True, encoding="utf-8", errors="replace", timeout=timeout)
    output.write_text(result.stdout + result.stderr, encoding="utf-8")
    return result.returncode


class Attempt:
    def __init__(self, directory, build):
        self.directory = directory
        self.build = build
        self.transcript = []
        self.decisions = []
        self.checks = []
        self.frames = []
        self.transaction = None

    def preview(self, *ops):
        return self.client.tool("studio_preview", scene=SCENE, operations=list(ops))

    def apply(self, operations):
        preview = self.preview(*operations)
        self.transaction = preview["transaction"]
        self.client.tool("apply_diff", transaction=self.transaction)
        return preview

    def reject(self, entity, interaction):
        self.client.tool("studio_preview", error=f"invalid interaction: {interaction}", scene=SCENE,
                         operations=[{"op":"transform","entity":entity,"interaction":interaction}])

    def diagnostic(self, name, steps, required_pointer):
        replay = name + ".replay.json"
        write(self.directory / replay, {"schemaVersion":1,"steps":steps})
        params = {"world":WORLD, "replay":replay, "backend":"cpu"}
        if self.transaction:
            params["transaction"] = self.transaction
        result = self.client.tool("studio_validate", **params)
        state = self.client.tool("read_state")
        assert state["tick"] == result["state"]["tick"], result
        if result["capture"]["status"] == "saved":
            self.frames.append(result["capture"]["file"])
        pointer = required_pointer.split(".")
        value = state
        for component in pointer:
            if not isinstance(value, dict) or component not in value:
                self.checks.append({"id":name,"requiredState":required_pointer,"passed":False,
                                    "issue":"Estado necessário ausente no MCP.", "diagnosticReport":result["report"]})
                break
            value = value[component]
        else:
            self.checks.append({"id":name,"requiredState":required_pointer,"value":value,
                                "passed":False,"issue":"Presença do campo não comprova a regra da missão.",
                                "diagnosticReport":result["report"]})
        return result

    def check_existing_door(self):
        self.decisions.append("Testei a porta existente primeiro para distinguir uma recusa por chave de uma porta que abre sem pré-requisito.")
        commands = [
            {"op":"move","dx":0,"dz":-5},
            {"op":"use"}
        ]
        source = self.directory / "01-acesso-direto.replay.json"
        write(source, commands)
        status = run_text([self.build / "studio", "simulate", self.directory / SCENE, source],
                          self.directory / "01-acesso-direto.result.json")
        data = json.loads((self.directory / "01-acesso-direto.result.json").read_text(encoding="utf-8"))
        assert status == 0 and data["ok"], data
        event = data["steps"][-1]["event"]
        self.checks.append({"id":"acesso-direto","expected":"recusa por falta de chave",
                            "observed":event,"passed":False})

    def run(self, code):
        unavailable = {
            "01": ("door", "locked_door", "gate.state"),
            "02": ("cabin", "patrol", "infected.alive"),
            "03": ("cabin", "extinguishable", "fire.state"),
            "07": ("supply.1", "timed_loot", "loot_bag.exists"),
            "09": ("radio", "quest_npc", "npc.quest_state"),
        }
        entity, kind, field = unavailable[code]
        self.client.tool("studio_inspect", scene=SCENE)
        self.client.exchange("tools/list")
        if code == "01":
            self.check_existing_door()
            self.decisions.append("Preparei três marcadores de cenário para checar autoria física. A chave fica como marcador inerte, pois uma coleta comum não comprovaria vínculo ao caixa-forte.")
            self.apply([
                {"op":"add","id":"p17.toolbox","label":"Marcador do pe-de-cabra","asset":"bancada.obj","position":[1.2,0,-3.7],"scale":0.55},
                {"op":"add","id":"p17.safe","label":"Marcador do caixa-forte","asset":"suprimentos.obj","position":[-4.05,0,-5.35],"scale":1.2},
                {"op":"add","id":"p17.key","label":"Marcador da chave","asset":"luz.obj","position":[-4.05,0.34,-5.35],"scale":0.35},
                {"op":"reparent","entity":"p17.key","parent":"p17.safe"},
            ])
        if code == "03":
            self.decisions.append("Validei só a parte física do bloqueio com um marcador sólido. Mantive o marcador de extintor inerte para separar colisão estática de extinção com consumo.")
            self.apply([
                {"op":"add","id":"p17.fire","label":"Marcador solido de incendio","asset":"suprimentos.obj","position":[-4.3,0,-2.5]},
                {"op":"transform","entity":"p17.fire","solid":True,
                 "collisionBoxes":[{"min":[-.92,0,-.33],"max":[.92,1.1,.46]}]},
                {"op":"add","id":"p17.extinguisher","label":"Marcador do extintor","asset":"luz.obj","position":[-4.0,0,-5.05],"scale":0.65},
            ])
        self.reject(entity, kind)
        self.decisions.append("O preview recusou a interação proposta. Inspecionei o estado pelo replay existente, sem inserir campos artificiais ou eventos forçados para satisfazer a asserção.")

        if code == "02":
            self.reject("supply.1", "spawn_on_death")
            self.decisions.append("Mantive o engradado da missão ausente, pois criar suprimento incondicional não verifica spawn após morte. O diagnóstico não comprova patrulha nem morte.")
        steps = [{"ticks":30},{"marker":"controle"}]
        if code == "03":
            steps.extend([{"ticks":58,"velocity":[0,0,-3]},{"contact":"p17.fire"}])
        if code == "07":
            steps = [{"ticks":1},{"marker":"referencia-sem-evento-de-morte"},
                     {"ticks":299},{"marker":"referencia-mais-299"},
                     {"ticks":1},{"marker":"referencia-mais-300"}]
        result = self.diagnostic("diagnostico-"+code, steps, field)
        if code == "03":
            self.checks.append({"id":"colisao-estatica","passed":result["replay"]["checks"][0]["ok"],
                                "scope":"Marcador sólido, sem regra de extinção."})
        if code == "07":
            self.decisions.append("Os três marcadores registram apenas a passagem do relógio. Sem morte de NPC no replay, eles não equivalem aos checkpoints da missão.")

    def network_control(self):
        self.decisions.append("Executei a prova de reinício existente separadamente. Ela permite verificar se o save tem o estado de missão exigido.")
        evidence = self.directory / "controle-reinicio"
        code = run_text([sys.executable, REPO / "tests/survival_mission.py", self.build / "reifnet",
                         self.build / "world", self.build / "reifmcp", REPO / "samples/network/survival.world.json",
                         REPO / "samples/network/survival.mission.json", evidence, "cpu"],
                        self.directory / "controle-reinicio.log", timeout=45)
        assert code == 0, code
        data = json.loads((evidence / "validation.json").read_text(encoding="utf-8"))
        assert data["ok"] and data["checks"]["restartPreserved"]
        restored = json.loads((evidence / "world-save.json").read_text(encoding="utf-8"))
        self.checks.append({"id":"reinicio-do-save-base","passed":True,"scope":"Controle da missão original da fase 1.4."})
        self.checks.append({"id":"quest_persistida","passed":False,"questFieldExists":"npc" in restored,
                            "scope":"O controle persistiu jogadores e stash. O estado do NPC não existe no save."})
        self.frames.extend(path.relative_to(self.directory).as_posix() for path in sorted(evidence.glob("*.bmp")))


def successful_transactions(transcript):
    applied, reverted = set(), set()
    for row in transcript:
        data = row.get("response", {}).get("result", {}).get("structuredContent", {}).get("data", {})
        if data.get("status") == "applied":
            applied.add(data["transaction"])
        if data.get("status") == "reverted":
            reverted.add(data["transaction"])
    return len(applied), len(applied & reverted)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("build", "out", "cmake", "ctest"):
        parser.add_argument("--"+option, type=Path, required=True)
    args = parser.parse_args()
    build, out = args.build.resolve(), args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    os.environ.setdefault("SDL_VIDEODRIVER", "offscreen")
    results = []
    for code, brief in BRIEFS.items():
        start = time.monotonic()
        target = out / code
        target.mkdir()
        shutil.copytree(REPO / "samples", target / "samples")
        original = REPO / "missions/phase17" / brief
        before = hashlib.sha256(original.read_bytes()).hexdigest()
        attempt = Attempt(target, build)
        error = None
        try:
            with Client(build / "reifmcp", target, attempt.transcript) as client:
                attempt.client = client
                attempt.run(code)
            if code == "09":
                attempt.network_control()
        except Exception as exc:
            error = str(exc)
        finally:
            assert before == hashlib.sha256(original.read_bytes()).hexdigest()
            write(target / "mcp.json", attempt.transcript)
        verification_start = time.monotonic()
        compile_code = run_text([args.cmake, "--build", build, "--parallel", "5"], target / "build.log")
        test_code = run_text([args.ctest, "--test-dir", build, "--output-on-failure", "-j5"],
                             target / "ctest.log") if compile_code == 0 else None
        end = time.monotonic()
        applied, reverts = successful_transactions(attempt.transcript)
        passed = error is None and bool(attempt.checks) and all(check["passed"] for check in attempt.checks)
        row = {"id":code,"brief":brief,"briefSha256":before,
               "missionPassed":passed,"executionError":error,"checks":attempt.checks,
               "decisions":attempt.decisions,"captures":attempt.frames,"transactionsApplied":applied,
               "plannedReversals":0,"unplannedReversals":reverts,"humanInterventions":0,
               "elapsedSeconds":round(end-start,4),"buildGreen":compile_code == test_code == 0,
               "timeToGreenSeconds":round(end-verification_start,4) if compile_code == test_code == 0 else None}
        write(target / "attempt.json", row)
        results.append(row)
        write(out / "pilot.json", results)
        print(json.dumps({"id":code,"passed":passed,"error":error,"green":row["buildGreen"]}), flush=True)


if __name__ == "__main__":
    main()

"""Build the deterministic sample catalog from a shared elevation function."""
import json
import math
import random
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "samples"
output = root / "expedition" / "cells"
output.mkdir(parents=True, exist_ok=True)

def altitude(x, z):
    hillside = min(1.0, abs(x) / 13.0)
    incline = 1.0 * math.sin(z * .081) + .57 * math.sin(z * .193 + .3)
    side = .43 * math.sin(x * .24 + z * .10) + hillside * (2.1 + 1.45 * math.cos(z * .05 + x * .118))
    return round(incline + side, 4)

for z in range(-1, 12):
    for x in range(-1, 2):
        rng = random.Random((z + 1) * 3 + (x + 1) + 29)
        grid = [altitude(x * 24 + dx * 2, z * 24 + dz * 2)
                for dz in range(13) for dx in range(13)]
        pines = []
        for _ in range(18):
            wx, wz = x * 24 + rng.uniform(1, 23), z * 24 + rng.uniform(1, 23)
            if abs(wx) > 3.5:
                pines.append([round(wx, 3), altitude(wx, wz), round(wz, 3)])
        (output / f"{x}_{z}.json").write_text(json.dumps(
            dict(heights=grid, pines=pines), separators=(",", ":")) + "\n")

source = json.loads((root / "outpost" / "scene.json").read_text())
source.update(id="expedition-rig", entities=[dict(id="survivor", label="Batedor", asset="@character",
               position=[.6, .04, -14], rotation=[0, 0, 0], scale=1, solid=False)])
source["terrain"] = dict(size=3, spacing=20, origin=-20, heights=[0]*9)
(root / "outpost" / "expedition.scene.json").write_text(json.dumps(source, indent=2) + "\n")

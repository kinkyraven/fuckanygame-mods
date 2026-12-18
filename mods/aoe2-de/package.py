"""Build the standalone companion, local AoE mod and FEG imports on Windows."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

HERE = Path(__file__).resolve().parent
OUT = HERE / "dist"
CSC = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
MOD = json.loads((HERE / "mod.json").read_bytes())


def profile():
    values = {v["name"]: v["max"] for v in MOD["variables"]}
    labels = {
        "active": "Match active", "pace": "Activity rhythm", "order": "Orders",
        "gather": "Resources gained", "build": "Construction", "villager": "Villager queued",
        "train": "Unit queued", "market": "Market trade", "research": "Research ordered",
        "advance": "Age advance ordered", "attack": "Attack or patrol", "unit_death": "Unit death",
    }
    zones, rows = [], []
    for name, label in labels.items():
        config = {"name": name}
        if name in values:
            config["range"] = {"min": 0, "max": values[name]}
        zones.append({"id": name, "name": label, "sceneId": "always", "kind": "mod",
                      "config": config, "reference": None})

    def pulse(level, hold, fade, cooldown):
        return {"type": "pulse", "level": level, "holdMs": hold, "fadeMs": fade, "cooldownMs": cooldown}

    def response(name, effect, mix="override"):
        rows.append({"source": {"zone": name, "read": "value" if name in values else "fires"},
                     "cells": [{"category": "vibrator", "channel": "vibe", "mix": mix, "response": effect}]})

    # Priority is top down. A long age-up fades back into the current economic rhythm.
    response("unit_death", pulse(82, 240, 520, 1200))
    rows[-1]["cells"].append({"category": "shocker", "channel": "shock", "mix": "override",
                              "response": pulse(10, 300, 0, 5000)})
    response("advance", pulse(76, 1400, 6300, 12000))
    response("attack", pulse(72, 350, 1350, 1300))
    response("research", pulse(65, 780, 3000, 3200))
    response("market", pulse(56, 90, 420, 600))
    response("build", pulse(60, 350, 1600, 1050))
    response("train", pulse(55, 220, 900, 1100))
    response("villager", pulse(48, 170, 1250, 1400))
    response("gather", pulse(10, 280, 1800, 2300), "add")
    response("order", pulse(6, 70, 390, 850), "add")
    response("pace", {"type": "track", "min": 0, "max": 100, "from": 0, "to": 78})
    assert {row["source"]["zone"] for row in rows[:-1]} == {e["name"] for e in MOD["events"]}
    return {
        "schema": 1, "id": "aoe2-de-vibrator", "name": "AoE2 DE Vibrator",
        "game": {"name": "Age of Empires II: Definitive Edition", "slug": MOD["game"]},
        "author": {"handle": MOD["author"]}, "capture": {"width": 1920, "height": 1080},
        "mod": {"name": MOD["name"]}, "mode": "visual", "pain": True,
        "startScene": "always", "scenes": [{"id": "always", "name": "Always"}], "zones": zones,
        "routing": {"requires": {"zone": "active", "read": "value"}, "rows": rows, "categories": [
            {"id": "vibrator", "label": "Vibrator", "kind": "vibrator", "enabled": True, "controls": ["vibe"]},
            {"id": "shocker", "label": "Shocker", "kind": "shocker", "enabled": False, "controls": ["shock"]},
        ]},
    }


def archive(path, files):
    with ZipFile(path, "w") as dest:
        for name, data in files.items():
            dest.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED)


def main():
    OUT.mkdir(exist_ok=True)
    exe = OUT / "feg-aoe2.exe"
    tests = OUT / "tests.exe"
    compile_args = [CSC, "/nologo", "/optimize+", "/warnaserror"]
    sdk = Path(os.environ["ProgramFiles(x86)"]) / "Windows Kits/10/UnionMetadata"
    metadata = max(sdk.glob("10.*/Windows.winmd"), key=lambda p: tuple(map(int, p.parent.name.split("."))))
    compile_args += [f"/r:{metadata}", "/r:System.Runtime.dll", "/r:System.Runtime.WindowsRuntime.dll",
                     "/r:System.Runtime.InteropServices.WindowsRuntime.dll"]
    sources = ["Replay.cs", "Match.cs", "Companion.cs", "Population.cs"]
    subprocess.run([*compile_args, "/main:Tests", f"/out:{tests}", *sources, "Tests.cs"], cwd=HERE, check=True)
    subprocess.run([tests], check=True)
    subprocess.run([*compile_args, f"/out:{exe}", *sources], cwd=HERE, check=True)
    signals = OUT / "feg-aoe2.anymod"
    bundle = OUT / "aoe2-de-vibrator.anygame"
    archive(signals, {"mod.json": (HERE / "mod.json").read_bytes(), "LICENSE": (HERE / "LICENSE").read_bytes(),
                      "companion.exe": exe.read_bytes()})
    archive(bundle, {"profile.json": json.dumps(profile(), indent=2).encode()})
    files = {p.name: p.read_bytes() for p in [exe, signals, bundle, HERE / "LICENSE", HERE / "README.md"]}
    files["FEG AoE2/info.json"] = json.dumps({"Title": "FEG AoE2", "Author": MOD["author"]}).encode()
    for path in sorted((HERE / "maps").glob("*")):
        folder = "xs" if path.suffix == ".xs" else "random-map-scripts"
        files[f"FEG AoE2/resources/_common/{folder}/{path.name}"] = path.read_bytes()
    release = OUT / f"feg-aoe2-{MOD['version']}.zip"
    archive(release, files)
    (OUT / "SHA256SUMS").write_text("".join(
        f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in [release, signals, bundle]), encoding="ascii")
    print(release)


if __name__ == "__main__":
    main()

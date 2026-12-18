"""Generate portable profiles for fuckanygame-GTAVIBootleg."""

import argparse
import json
from itertools import product
from pathlib import Path
from tempfile import NamedTemporaryFile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


GAME = {"name": "Grand Theft Auto VI", "slug": "grand-theft-auto-vi"}
TRANSPORTS = {"openshock": "openShock", "estim": "beautifulEstim"}
CHANNELS = {"openshock": "shock", "estim": "pleasure"}
VALUES = {"active": ("Player active", 1), "health": ("Health", 100),
          "dead": ("Dead", 1), "wanted": ("Wanted stars", 6)}
EVENTS = {"damage": "Damage", "wanted_up": "Star gained", "respawn": "Respawn", "healed": "Healing"}


def zone(name: str) -> dict:
    config = {"name": name}
    if name in VALUES:
        label, maximum = VALUES[name]
        config["range"] = {"min": 0, "max": maximum}
    else:
        label = EVENTS[name]
    return {"id": name, "sceneId": "always", "kind": "mod", "name": label,
            "config": config, "reference": None}


def source(name: str) -> dict:
    return {"zone": name, "read": "value" if name in VALUES else "fires"}


def track(maximum: int, start: int, end: int) -> dict:
    return {"type": "track", "min": 0, "max": maximum, "from": start, "to": end}


def pulse(level: int, hold=0, fade=0, cooldown=0) -> dict:
    return {"type": "pulse", "level": level, "holdMs": hold, "fadeMs": fade, "cooldownMs": cooldown}


def templates():
    for estim, shock, wanted in product((False, True), repeat=3):
        labels = ["Wanted" if wanted else "Health"]
        categories = [{"id": "ossm", "label": "OSSM", "kind": "stroker", "enabled": True}]
        rows = {name: [] for name in ("dead", "damage", "respawn", "healed", "wanted_up", "wanted", "health")}

        def route(signal: str, category: str, channel: str, response: dict, mix="override"):
            rows[signal].append({"category": category, "channel": channel, "mix": mix, "response": response})

        route("dead", "ossm", "speed", {"type": "while", "level": 100})
        route("damage", "ossm", "speed", pulse(100, hold=500))
        if wanted:
            route("wanted_up", "ossm", "speed", pulse(100, fade=3000))
        route("health", "ossm", "speed", track(100, 100, 10))
        if shock:
            labels.append("OpenShock")
            categories.append({"id": "openshock", "label": "OpenShock", "kind": "shocker", "enabled": False})
            route("damage", "openshock", "shock", pulse(10, hold=300, cooldown=2000))
        if estim:
            labels.append("Estim")
            categories.append({"id": "estim", "label": "Beautiful Estim", "kind": "estim",
                               "enabled": False, "muteWhen": source("dead")})
            route("damage", "estim", "pleasure", pulse(30, fade=500))
            route("respawn", "estim", "pleasure", pulse(18, fade=1000))
            route("healed", "estim", "pleasure", pulse(14, fade=800))
            route("wanted_up", "estim", "pleasure", pulse(6, fade=3000), "add")
            route("wanted", "estim", "pleasure", track(6, 0, 6), "add")
            route("health", "estim", "pleasure", track(100, 14, 5))

        routing = {"categories": categories, "requires": source("active"), "resetOn": source("respawn"),
                   "rows": [{"source": source(key), "cells": cells} for key, cells in rows.items() if cells]}
        inputs = dict.fromkeys(["active", "respawn", *(key for key, cells in rows.items() if cells)])
        yield {
            "schema": 1, "id": "gta-vi-" + "-".join(labels).lower(),
            "name": " \u00b7 ".join(labels) if len(labels) > 1 else f"OSSM {labels[0]}",
            "game": GAME, "author": {"handle": "KinkyRaven"},
            "capture": {"width": 3840, "height": 2160},
            "mod": {"name": "fuckanygame-GTAVIBootleg"}, "mode": "visual", "pain": shock,
            "startScene": "always", "scenes": [{"id": "always", "name": "Always"}],
            "zones": [zone(name) for name in inputs], "routing": routing,
        }


def encode(value: dict) -> bytes:
    return (json.dumps(value, indent=2, ensure_ascii=False) + "\n").encode()


def bundles(output: Path):
    output.mkdir(parents=True, exist_ok=True)
    for profile in templates():
        with ZipFile(output / f"{profile['id']}.anygame", "w") as archive:
            archive.writestr(ZipInfo("profile.json"), encode(profile), compress_type=ZIP_DEFLATED)


def install(data: Path):
    for profile in templates():
        folder = data / "profiles" / profile["id"]
        if folder.exists():
            print("Kept", folder.name)
            continue
        folder.mkdir(parents=True)
        local = {"schema": 1, "origin": "own", "captureChoice": "0", "captureApp": "vodka.exe"}
        (folder / "local.json").write_bytes(encode(local))
        (folder / "profile.json").write_bytes(encode(profile))
        print("Installed", folder.name)


def replace_json(path: Path, values: dict):
    with NamedTemporaryFile(dir=path.parent, delete=False) as temp:
        temp.write(encode(values))
    Path(temp.name).replace(path)


def binding_key(role: str) -> str:
    channel = CHANNELS[role]
    return f"category:{role}:{channel}:{channel}"


def bind(data: Path):
    """Opt in only untouched optional categories with one unambiguous saved device."""
    devices = data / "devices.json"
    if not devices.is_file():
        print("No saved devices")
        return
    saved = json.loads(devices.read_bytes())["devices"]
    ids = [row.get("id") for row in saved]
    targets = {}
    for role, transport in TRANSPORTS.items():
        matches = [row.get("id") for row in saved if row.get("transport") == transport]
        candidate = matches[0] if len(matches) == 1 else None
        if isinstance(candidate, str) and candidate.strip() and ids.count(candidate) == 1:
            targets[role] = candidate

    for template in templates():
        folder = data / "profiles" / template["id"]
        profile_path, local_path = folder / "profile.json", folder / "local.json"
        if not profile_path.is_file() or not local_path.is_file():
            continue
        profile = json.loads(profile_path.read_bytes())
        local = json.loads(local_path.read_bytes())
        if local.get("origin") != "own" or local.get("schema") != 1:
            continue
        toys = local.setdefault("driveToys", {})
        # Allow previously bound roles but never silently change edited responses.
        for category in template["routing"]["categories"]:
            if category["id"] in TRANSPORTS and toys.get(binding_key(category["id"])):
                category["enabled"] = True
        if profile != template:
            continue
        bound = []
        for category in profile["routing"]["categories"]:
            role = category["id"]
            if role not in targets or category["enabled"]:
                continue
            key = binding_key(role)
            if key in toys or "category:" + role in toys:
                continue
            toys[key] = [targets[role]]
            category["enabled"] = True
            bound.append(role)
        if bound:
            replace_json(local_path, local)
            replace_json(profile_path, profile)
            print("Bound", folder.name, *bound)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    action = cli.add_mutually_exclusive_group(required=True)
    action.add_argument("--bundles", type=Path, metavar="OUTPUT")
    action.add_argument("--install", type=Path, metavar="APP_DATA")
    action.add_argument("--bind", type=Path, metavar="APP_DATA")
    options = cli.parse_args()
    if options.bundles:
        bundles(options.bundles)
    elif options.install:
        install(options.install)
    else:
        bind(options.bind)

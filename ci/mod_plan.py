"""Release rules shared by public CI and the publisher's separately reviewed copy."""
import hashlib
import json
import re

RUNNERS = {"windows": "windows-2022", "linux": "ubuntu-24.04", "macos": "macos-latest"}
# Desktop stores games in folders and rejects Windows device names on every OS.
SLUG = r"(?!(?:con|prn|aux|nul|(?:com|lpt)[1-9])(?:/|$))[a-z0-9][a-z0-9-]{0,63}"
BUILD = r"[0-9]+(?:\.[0-9]+){0,3}"
MANIFEST = re.compile(rf"mods/({SLUG})(?:/(windows|linux|macos)/(shared|{BUILD}))?/mod\.json")
# Published pre-target packages differ from the telemetry sources at these versions.
# Never give those bytes a second identity, even by moving a manifest.
LEGACY = {
    ("the-elder-scrolls-v-skyrim-special-edition", "SexMods for Skyrim"): "0.1.1",
    ("cyberpunk-2077", "SexMods for Cyberpunk 2077"): "0.1.1",
    ("age-of-empires-ii-definitive-edition", "FEG AoE2 DE"): "0.1.1",
}
# The desktop infers a Windows target for these older, untargeted packages.
INFERRED_TARGETS = set(LEGACY) | {
    ("grand-theft-auto-vi", "fuckanygame-GTAVIBootleg"),
    ("deadlock", "FEG Deadlock"),
}
COMMONLIB = "a66dd5516dc55634856e5f779750455e2f9e8794"


def version(text):
    if not isinstance(text, str) or len(text) > 32 or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", text):
        raise ValueError(f"Expected a numeric x.y.z release, got {text!r}")
    return tuple(map(int, text.split(".")))


def release_inputs(files, folder, paths=None):
    """The PR selector and the published fingerprint must agree, including deletions."""
    base = "mods/" + folder.split("/")[0] + "/"
    variant = f"mods/{folder}/"
    platform = json.loads(files[variant + "mod.json"]).get("target", {}).get("os")

    def own(path):
        if not path.startswith(base):
            return False
        if path == base + "mod.json":
            return variant == base
        parts = path[len(base):].split("/", 2)
        if len(parts) == 1 or parts[0] not in RUNNERS:
            return True
        if platform and parts[0] != platform:
            return False
        # Only a sibling with its own manifest is isolated. OS sources can be shared.
        directory = f"{base}{parts[0]}/{parts[1]}/"
        return directory == variant or directory + "mod.json" not in files

    config = [data for path, data in files.items() if own(path) and
              path.endswith(("CMakeLists.txt", ".cmake", ".ps1", ".py", ".toml", ".cpp", ".h", ".hpp"))]
    sdk = any(b"sdk/cpp" in data.replace(b"\\", b"/") or b"fag_stim.hpp" in data for data in config)
    about = any(b"about.toml" in data for data in config)
    return {p for p in (files if paths is None else paths)
            if own(p) or (sdk and p.startswith("sdk/cpp/")) or (about and p == "about.toml")}


def inputs(files, folder):
    digest = hashlib.sha256()
    for path in sorted(release_inputs(files, folder)):
        digest.update(path.encode() + b"\0" + hashlib.sha256(files[path]).digest())
    return digest.hexdigest()


def releases(files, previous):
    """Classify the whole reviewed tree, independently of the preceding push."""
    seen = set()
    for path in sorted(files):
        if not path.startswith("mods/") or not path.endswith("/mod.json"):
            continue
        match = MANIFEST.fullmatch(path)
        if not match:
            raise ValueError(f"Invalid release path: {path}")
        slug, platform, build = match.groups()
        folder = path[5:-9]
        doc = json.loads(files[path])
        game, name, number = (doc[k] for k in ("game", "name", "version"))
        title = doc.get("gameName", game)
        if game == "training-dummy" or (game in ("counter-strike-2", "dota-2") and name == "Game State Integration"):
            raise ValueError(f"Reserved desktop integration: {path}")
        if (doc.get("schema") != 1 or not re.fullmatch(SLUG, game) or not name.strip()
                or not name.isprintable() or name != name.strip() or len(name) > 64
                or not isinstance(title, str) or not title.strip() or len(title) > 128 or not title.isprintable()
                or not re.fullmatch(r"[A-Za-z0-9._-]{1,32}", number)
                or (doc.get("files") and not doc.get("find", {}).get("exe"))
                or type(doc.get("draft", False)) is not bool or type(doc.get("stimuli", False)) is not bool):
            raise ValueError(f"Invalid manifest: {path}")
        target = doc.get("target", {})
        os = target.get("os", "windows")
        builds = sorted(target.get("gameVersions", []))
        if (os not in RUNNERS or set(target) - {"os", "gameVersions"}
                or ("target" in doc and "os" not in target) or not isinstance(target.get("gameVersions", []), list)
                or len(set(builds)) != len(builds) or len(builds) > 64
                or any(not re.fullmatch(BUILD, v) or len(v) > 32 or any(int(i) > 4294967295 for i in v.split(".")) for v in builds)):
            raise ValueError(f"Invalid target: {path}")
        label = builds[0] if len(builds) == 1 else "shared"
        if platform and (not target or (platform, build) != (os, label)):
            raise ValueError(f"Expected mods/{slug}/{os}/{label}/mod.json")
        key = f"{slug}-{os}-{label}" if target else slug
        identity = (game, name, target.get("os"), tuple(builds))
        if key in seen or identity in seen:
            raise ValueError(f"Duplicate release target: {folder}")
        seen.update([key, identity])
        record = {"game": game, "name": name, "version": number, "target": target,
                  "inputs": inputs(files, folder)}
        old = previous.get(folder)
        if number == "dev" or doc.get("draft"):
            state = "draft"
        elif (game, name) in LEGACY and version(number) <= version(LEGACY[game, name]):
            state = "legacy"
        elif not target and (game, name) in INFERRED_TARGETS:
            raise ValueError(f"{folder}: declare the target explicitly for this legacy mod")
        elif old == record:
            state = "unchanged"
        else:
            current = version(number)
            for old_path, prior in previous.items():
                if (old_path == folder or (prior["game"], prior["name"], prior["target"].get("os"),
                       tuple(sorted(prior["target"].get("gameVersions", [])))) == identity):
                    if current <= version(prior["version"]):
                        raise ValueError(f"{folder}: changed release needs a newer version than {prior['version']}")
            state = "release"
        scripted = any(f"mods/{folder}/{script}.{ext}" in files for script in ("test", "package") for ext in ("py", "ps1"))
        runner = RUNNERS[os] if scripted else RUNNERS["linux"]
        yield {"folder": folder, "key": key, "runner": runner, "state": state, "record": record}

"""Plan from the complete tree, test builds and stage one data-only artifact per target."""
import argparse
import base64
import hashlib
import json
import math
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
from urllib.error import HTTPError
from urllib.request import Request, urlopen
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from mod_plan import COMMONLIB, MANIFEST, releases, release_inputs

ROOT = Path(__file__).resolve().parents[1]
CATALOG = "https://fuckanygamecdn.kinkyraven.com/mods/catalog-v1.json"
MIB = 1024 * 1024


def git(*args, cwd=ROOT):
    return subprocess.check_output(["git", *args], cwd=cwd, text=True).strip()


def sources():
    paths = git("ls-files", "-z", "--", "mods", "sdk", "about.toml").split("\0")
    return {p: (ROOT / p).read_bytes() for p in paths if p}


def published():
    key = os.environ.get("MOD_CATALOG_PUBLIC_KEY")
    if not key:
        if os.environ.get("GITHUB_REPOSITORY") == "kinkyraven/fuckanygame-mods":
            raise ValueError("Configure MOD_CATALOG_PUBLIC_KEY before enabling releases")
        # New repository or fork. The private publisher always reconciles again.
        return {}
    request = Request(CATALOG, headers={"User-Agent": "FuckAnyGame/ModCatalog"})
    try:
        with urlopen(request, timeout=15) as response:
            raw = response.read(2 * MIB + 1)
    except HTTPError as error:
        if error.code == 404:
            return {}
        raise
    if len(raw) > 2 * MIB:
        raise ValueError("Oversized catalog")
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
    envelope = json.loads(raw)
    data = base64.b64decode(envelope["payload"], validate=True)
    public = Ed25519PublicKey.from_public_bytes(base64.b64decode(key, validate=True))
    public.verify(base64.b64decode(envelope["signature"], validate=True), data)
    catalog = json.loads(data)
    if catalog["kind"] != "mods" or catalog["schema"] != 1:
        raise ValueError("Unexpected catalog")
    return catalog["releases"]


def verify_signals(doc):
    """Catch protocol errors in the PR before scheduling a native build."""
    if doc["schema"] != 1 or not (doc.get("events") or doc.get("variables") or doc.get("stimuli")):
        raise ValueError("Declare at least one signal or direct responses")
    for kind in ("events", "variables"):
        signals = doc.get(kind, [])
        if not isinstance(signals, list) or len(signals) > 64:
            raise ValueError(f"Expected a list of up to 64 {kind}")
        seen = set()
        for signal in signals:
            name = signal.get("name") if isinstance(signal, dict) else None
            if not isinstance(name, str) or not re.fullmatch("[a-zA-Z0-9_.]{1,48}", name) or name.lower() in seen:
                raise ValueError(f"Invalid or repeated name in {kind}: {name!r}")
            seen.add(name.lower())
            note = signal.get("note")
            if note is not None and (not isinstance(note, str) or len(note) > 140):
                raise ValueError(f"Invalid note for {name}")
            if kind == "variables":
                low, high = signal.get("min"), signal.get("max")
                for bound in (low, high):
                    if bound is not None and (type(bound) not in (int, float) or not math.isfinite(bound)):
                        raise ValueError(f"Invalid range for {name}")
                if low is not None and high is not None and low >= high:
                    raise ValueError(f"Expected min < max for {name}")


def matrix(files, previous, pr, changed=None):
    jobs = []
    for item in releases(files, previous):
        folder, state = item["folder"], item["state"]
        if pr and changed is not None and not release_inputs(files, folder, changed):
            continue
        if state == "legacy":
            print(f"::warning::{folder} is held at a published version. A newer version is required.", file=sys.stderr)
        if (pr and state != "unchanged") or state == "release":
            verify_signals(json.loads(files[f"mods/{folder}/mod.json"]))
            # A variant can depend on shared source directories above its build folder.
            jobs.append({"mod": folder.split("/", 1)[0], "folder": folder,
                         "key": item["key"], "runner": item["runner"]})
        else:
            print(f"Skipping {folder} ({state})", file=sys.stderr)
    return {"include": jobs}


def run_script(folder, stem):
    for ext in ("py", "ps1"):
        script = folder / f"{stem}.{ext}"
        if script.is_file():
            shell = [sys.executable, "-B"] if ext == "py" else [
                "powershell.exe" if os.name == "nt" else "pwsh", "-NoProfile", "-File"]
            subprocess.run([*shell, script], check=True, cwd=folder)
            return True
    return False


def checked_archive(path):
    if path.stat().st_size > 20 * MIB:
        raise ValueError(f"Oversized archive: {path}")
    with ZipFile(path) as archive:
        entries = archive.infolist()
        if len(entries) > 64 or sum(f.file_size for f in entries) > 40 * MIB:
            raise ValueError(f"Oversized contents: {path}")
        files = {}
        for item in entries:
            name = item.filename
            if (not name or "\\" in name or ":" in name or item.file_size > 20 * MIB
                    or any(p in ("", ".", "..") or p.endswith((".", " ")) for p in name.split("/"))
                    or name.casefold() in {p.casefold() for p in files}
                    or (item.external_attr >> 28) == 10):
                raise ValueError(f"Unsafe entry in {path}: {name}")
            files[name] = archive.read(item)
        return files


def verify_package(folder, package, manual=None):
    doc = json.loads((folder / "mod.json").read_bytes())
    files = checked_archive(package)
    if files.get("mod.json") != (folder / "mod.json").read_bytes() or len(files["mod.json"]) > 65536:
        raise ValueError("Mismatched mod.json")
    verify_signals(doc)
    for file in ("LICENSE", "DETAILS.md", "THIRD-PARTY-NOTICES.txt"):
        source = folder / file
        if source.exists() and files.get(file) != source.read_bytes():
            raise ValueError(f"Missing or changed {file}")
    required = set()
    if doc.get("framework") == "Windows companion" or "companion.exe" in files:
        required.update(["companion.exe", "README.md", "LICENSE"])
    if folder.name == "deadlock":
        required.update(["companion.exe", "feg-deadlock.vpk", "THIRD-PARTY.txt", "README.md"])
    if folder.name == "aoe2-de":
        required.update(["DETAILS.md", "FEG AoE2/info.json"])
        for path in (folder / "maps").glob("*"):
            kind = "xs" if path.suffix == ".xs" else "random-map-scripts"
            required.add(f"FEG AoE2/resources/_common/{kind}/{path.name}")
    if folder.name == "gta-vi":
        required.update(["VISE.txt", "THIRD-PARTY.txt"])
    if any(not files.get(p) for p in required):
        raise ValueError(f"Incomplete package: {sorted(required - files.keys())}")
    if "companion.exe" in files and (doc.get("target", {}).get("os") != "windows"
            or any(item["path"] == "companion.exe" for item in doc.get("files", []))):
        raise ValueError("Invalid companion target: use Windows and keep companion.exe out of game files")
    native = checked_archive(manual) if manual else {}
    for spec in doc.get("files", []):
        source = spec["path"]
        destination = f"{spec['to']}/{PurePosixPath(source).name}"
        if not files.get(source) or (manual and native.get(destination) != files[source]):
            raise ValueError(f"Missing or inconsistent game file: {source}")
    if manual and "companion.exe" in files:
        executables = [data for name, data in native.items() if name.endswith(".exe")]
        if executables != [files["companion.exe"]] or any(native.get(p) != files[p] for p in required - {"companion.exe"}):
            raise ValueError("Manual companion archive differs")


def build(folder, commit, out):
    doc = json.loads((folder / "mod.json").read_bytes())
    run_script(folder, "test")
    dist = folder / "dist"
    if not run_script(folder, "package"):
        if doc.get("files") or doc.get("framework") == "Windows companion":
            raise ValueError("Missing package script")
        dist.mkdir(exist_ok=True)
        with ZipFile(dist / "signals.anymod", "w") as package:
            for name in ["mod.json", "LICENSE", "README.md", "DETAILS.md", "THIRD-PARTY-NOTICES.txt"]:
                if (folder / name).is_file():
                    package.writestr(ZipInfo(name), (folder / name).read_bytes(), compress_type=ZIP_DEFLATED)
    if folder.name == "skyrim-se":
        vendor = ROOT / "target/skyrim-se/build/_deps/commonlibsse-src"
        if (git("rev-parse", "HEAD", cwd=vendor) != COMMONLIB or git("status", "--porcelain", "-uno", cwd=vendor)
                or f"GIT_TAG {COMMONLIB}" not in (folder / "CMakeLists.txt").read_text(encoding="utf-8")):
            raise ValueError("Skyrim dependency differs from the pinned source")
    # Scripts may provide aliases for one byte-identical package (GTA VI).
    packages = list(dist.glob("*.anymod"))
    if len({hashlib.sha256(p.read_bytes()).digest() for p in packages}) != 1:
        raise ValueError(f"Expected one package in {dist}")
    manuals = list(dist.glob("*.zip"))
    if len(manuals) > 1:
        raise ValueError(f"Ambiguous manual package in {dist}")
    package = packages[0]
    verify_package(folder, package, manuals[0] if manuals else None)
    out.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(package, out / "mod.anymod")
    receipt = {"commit": commit, "folder": folder.relative_to(ROOT / "mods").as_posix(),
               "sha256": hashlib.sha256(package.read_bytes()).hexdigest()}
    (out / "release.json").write_text(json.dumps(receipt), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["matrix", "build"])
    parser.add_argument("--folder")
    parser.add_argument("--online", action="store_true")
    parser.add_argument("--pr", action="store_true")
    args = parser.parse_args()
    sha = git("rev-parse", "HEAD")
    if sha != os.environ.get("GITHUB_SHA", sha):
        raise ValueError("Unexpected checkout")
    if args.action == "matrix":
        tree = sources()
        # A PR checkout is GitHub's synthetic merge. Its first parent is the exact base.
        changed = git("diff", "--no-renames", "--name-only", "-z", "HEAD^1", "HEAD").split("\0") if args.pr else None
        print(json.dumps(matrix(tree, published() if args.online else {}, args.pr, changed), separators=(",", ":")))
    else:
        if not args.folder or not MANIFEST.fullmatch(f"mods/{args.folder}/mod.json"):
            raise ValueError("Unknown target")
        build(ROOT / "mods" / args.folder, sha, ROOT / "target/artifact")
        if os.environ.get("GITHUB_ACTIONS") and (git("diff", "--name-only", "HEAD") or git("rev-parse", "HEAD") != sha):
            raise ValueError("Build changed reviewed sources")

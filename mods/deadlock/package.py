"""Build the Windows companion, compiled Panorama add-on and FEG signals."""

import hashlib
import json
import os
import subprocess
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZIP_DEFLATED, ZipFile

HERE = Path(__file__).resolve().parent
DIST = HERE / "dist"
COMPILER = HERE / "target/modlock.exe"
URL = "https://github.com/paralin/modlock/releases/download/v0.1.153/modlock-windows-amd64.exe"
SHA256 = "960769b7b313f4c8eaad62fa504f1f872ec06d8e23e705429212f0d91bf0b58f"


def build_addon():
    if not COMPILER.exists():
        with urlopen(URL, timeout=90) as response:
            binary = response.read()
        if hashlib.sha256(binary).hexdigest() != SHA256:
            raise ValueError("Invalid Modlock download")
        COMPILER.write_bytes(binary)
    if hashlib.sha256(COMPILER.read_bytes()).hexdigest() != SHA256:
        raise ValueError("Unexpected Modlock executable")

    def modlock(*args):
        return subprocess.check_output([COMPILER, "panorama", *args], cwd=HERE,
                                       env={**os.environ, "MODLOCK_NO_UPDATE_CHECK": "1"})

    addon = DIST / "feg-deadlock.vpk"
    modlock("compile", "-o", addon, "addon")
    layout = modlock("decompile", "--archive", addon, "panorama/layout/hud_data_feed.vxml_c")
    if b"s2r://panorama/scripts/feg_deadlock.vjs" not in layout:
        raise ValueError("Missing FEG script include")
    script = modlock("decompile", "--archive", addon, "panorama/scripts/feg_deadlock.vjs_c")
    subprocess.run(["node", "test_hud.cjs"], input=script, cwd=HERE, check=True)
    return addon


def main():
    for action in ("test", "build"):
        subprocess.run(["cargo", action, "--release", "--locked", "--target-dir", "target"],
                       cwd=HERE, check=True)
    report = HERE / "target/notices.json"
    subprocess.run(["cargo", "about", "generate", "-c", "../../about.toml",
                    "--format", "json", "-o", report], cwd=HERE, check=True)
    notices = []
    for license in json.loads(report.read_bytes())["licenses"]:
        crates = [item["crate"] for item in license["used_by"]]
        notices.append(", ".join(f"{c['name']} {c['version']}" for c in crates))
        notices.append(license["text"])

    DIST.mkdir(exist_ok=True)
    addon = build_addon()
    signals = DIST / "feg-deadlock.anymod"
    with ZipFile(signals, "w", ZIP_DEFLATED) as package:
        package.write(HERE / "mod.json", "mod.json")
        package.write(HERE / "LICENSE", "LICENSE")
    with ZipFile(DIST / "feg-deadlock.zip", "w", ZIP_DEFLATED) as package:
        for path in [HERE / "target/release/feg-deadlock.exe", HERE / "README.md", HERE / "LICENSE", signals, addon]:
            package.write(path, path.name)
        package.writestr("THIRD-PARTY.txt", "\n\n".join(notices))


if __name__ == "__main__":
    main()

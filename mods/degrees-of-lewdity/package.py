"""Test and build the Windows companion, then package it with its signals."""

import json
import os
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

HERE = Path(__file__).resolve().parent
DIST = HERE / "dist"


def main():
    subprocess.run(["node", "test_signals.cjs"], cwd=HERE, check=True)
    # Keep the builder's home folder out of the public companion.
    env = {**os.environ, "CARGO_ENCODED_RUSTFLAGS": f"--remap-path-prefix={Path.home()}=~"}
    for action in ("test", "build"):
        subprocess.run(["cargo", action, "--release", "--locked", "--target-dir", "target"],
                       cwd=HERE, env=env, check=True)
    report = HERE / "target/notices.json"
    subprocess.run(["cargo", "about", "generate", "-c", "../../about.toml",
                    "--format", "json", "-o", report], cwd=HERE, check=True)
    notices = []
    for license in json.loads(report.read_bytes())["licenses"]:
        crates = [item["crate"] for item in license["used_by"]]
        notices.append(", ".join(f"{c['name']} {c['version']}" for c in crates))
        notices.append(license["text"])

    DIST.mkdir(exist_ok=True)
    files = {name: (HERE / name).read_bytes() for name in ("mod.json", "README.md", "LICENSE")}
    files["companion.exe"] = (HERE / "target/release/feg-degrees-of-lewdity.exe").read_bytes()
    files["THIRD-PARTY.txt"] = "\n\n".join(notices).encode()
    with ZipFile(DIST / "feg-degrees-of-lewdity.anymod", "w") as package:
        for name, data in files.items():
            package.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED)


if __name__ == "__main__":
    main()

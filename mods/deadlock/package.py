"""Build the standalone Windows companion and an importable signal manifest."""

import json
import subprocess
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

HERE = Path(__file__).resolve().parent
DIST = HERE / "dist"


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
    signals = DIST / "feg-deadlock.anymod"
    with ZipFile(signals, "w", ZIP_DEFLATED) as package:
        package.write(HERE / "mod.json", "mod.json")
        package.write(HERE / "LICENSE", "LICENSE")
    with ZipFile(DIST / "feg-deadlock.zip", "w", ZIP_DEFLATED) as package:
        for path in [HERE / "target/release/feg-deadlock.exe", HERE / "README.md", HERE / "LICENSE", signals]:
            package.write(path, path.name)
        package.writestr("THIRD-PARTY.txt", "\n\n".join(notices))


if __name__ == "__main__":
    main()

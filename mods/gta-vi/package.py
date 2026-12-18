"""Build and test the Windows plugin, then package the mod and eight profiles."""

import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1] / "target/gta-vi"
DIST = HERE / "dist"
SDK = "VISE-Developer-SDK-0.6.2-windows-x64"
SHA256 = "657ff44c7fb4732bc5bbc51aec931e68908ab1640f7fe12e8d88d0fa04ff12ab"


def developer_sdk() -> Path:
    archive = OUT / f"{SDK}.zip"
    if not archive.exists():
        url = f"https://github.com/letilav0/VISE/releases/download/v0.6.2/{archive.name}"
        with urlopen(url, timeout=60) as response:
            archive.write_bytes(response.read())
    if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
        raise ValueError(f"VISE SDK checksum mismatch: {archive}")
    with ZipFile(archive) as sdk:
        sdk.extractall(OUT / SDK)
    return OUT / SDK / "VISE-Offline-Luau-0.1.0-windows-x64"


def run(*args):
    subprocess.run(args, cwd=HERE, check=True)


def write_archive(path: Path, files: dict[str, Path]):
    # Fixed timestamps keep the digest stable when repacking the same binaries.
    with ZipFile(path, "w") as archive:
        for name, source in files.items():
            archive.writestr(ZipInfo(name), source.read_bytes(), compress_type=ZIP_DEFLATED)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    sdk = developer_sdk()
    rumble = OUT / "rumble"
    env = {**os.environ, "CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_RUSTFLAGS": "-C target-feature=+crt-static"}
    for action in ("test", "build"):
        subprocess.run(["cargo", action, "--locked", "--release", "--manifest-path", HERE / "rumble/Cargo.toml",
                        "--target-dir", rumble], cwd=HERE, env=env, check=True)
    build = OUT / "build"
    run("cmake", "-S", HERE, "-B", build, "-A", "x64", f"-DCMAKE_PREFIX_PATH={sdk}",
        f"-DRUMBLE_LIB:FILEPATH={rumble / 'release/fag_vodka_rumble.lib'}")
    run("cmake", "--build", build, "--config", "Release", "--parallel")
    run("ctest", "--test-dir", build, "-C", "Release", "--output-on-failure")
    run(sys.executable, "-B", "profiles/test_profiles.py")

    DIST.mkdir(exist_ok=True)
    manifest = json.loads((HERE / "mod.json").read_bytes())
    release = f"{HERE.name}-{manifest['version']}"
    binaries = {item["path"]: build / "Release" / item["path"] for item in manifest["files"]}
    license_files = {
        "LICENSE": HERE / "LICENSE",
        "VISE.txt": sdk / "licenses/VISE.txt",
        "THIRD-PARTY.txt": HERE / "rumble/THIRD-PARTY.txt",
    }
    package = DIST / f"{release}.anymod"
    write_archive(package, {"mod.json": HERE / "mod.json", **binaries, **license_files})
    (DIST / f"{manifest['name']}.anymod").write_bytes(package.read_bytes())
    native = {f"{item['to']}/{item['path']}": binaries[item["path"]] for item in manifest["files"]}
    write_archive(DIST / f"{release}.zip", {**native, **license_files})
    run(sys.executable, "-B", "profiles/profiles.py", "--bundles", DIST / "profiles")
    print(DIST)


if __name__ == "__main__":
    main()

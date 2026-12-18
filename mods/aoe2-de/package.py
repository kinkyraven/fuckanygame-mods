"""Build the standalone companion, local AoE mod and signal package on Windows."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

HERE = Path(__file__).resolve().parent
OUT = HERE / "dist"
CSC = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
# Release builds use Roslyn so FAG can pin a reproducible executable hash.
if "VSINSTALLDIR" in os.environ:
    CSC = Path(os.environ["VSINSTALLDIR"]) / "MSBuild/Current/Bin/Roslyn/csc.exe"
MOD = json.loads((HERE / "mod.json").read_bytes())


def archive(path, files):
    with ZipFile(path, "w") as dest:
        for name, data in files.items():
            dest.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED)


def main():
    OUT.mkdir(exist_ok=True)
    exe = OUT / "feg-aoe2.exe"
    tests = OUT / "tests.exe"
    compile_args = [CSC, "/nologo", "/optimize+", "/warnaserror"]
    if CSC.parent.name == "Roslyn":
        compile_args.append("/deterministic")
    sdk = Path(os.environ["ProgramFiles(x86)"]) / "Windows Kits/10/UnionMetadata"
    metadata = max(sdk.glob("10.*/Windows.winmd"), key=lambda p: tuple(map(int, p.parent.name.split("."))))
    compile_args += [f"/r:{metadata}", "/r:System.Runtime.dll", "/r:System.Runtime.WindowsRuntime.dll",
                     "/r:System.Runtime.InteropServices.WindowsRuntime.dll"]
    sources = ["Replay.cs", "Match.cs", "Losses.cs", "Companion.cs", "Population.cs"]
    subprocess.run([*compile_args, "/main:Tests", f"/out:{tests}", *sources, "Tests.cs"], cwd=HERE, check=True)
    subprocess.run([tests], check=True)
    subprocess.run([*compile_args, f"/out:{exe}", *sources], cwd=HERE, check=True)
    signals = OUT / "feg-aoe2.anymod"
    archive(signals, {"mod.json": (HERE / "mod.json").read_bytes(), "LICENSE": (HERE / "LICENSE").read_bytes(),
                      "companion.exe": exe.read_bytes()})
    files = {p.name: p.read_bytes() for p in [exe, signals, HERE / "LICENSE", HERE / "README.md", HERE / "DETAILS.md"]}
    files["FEG AoE2/info.json"] = json.dumps({"Title": "FEG AoE2", "Author": MOD["author"]}).encode()
    for path in sorted((HERE / "maps").glob("*")):
        folder = "xs" if path.suffix == ".xs" else "random-map-scripts"
        files[f"FEG AoE2/resources/_common/{folder}/{path.name}"] = path.read_bytes()
    release = OUT / f"feg-aoe2-{MOD['version']}.zip"
    archive(release, files)
    (OUT / "SHA256SUMS").write_text("".join(
        f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in [release, signals]), encoding="ascii")
    print(release)


if __name__ == "__main__":
    main()

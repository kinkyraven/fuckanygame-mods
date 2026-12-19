# Skyrim Special Edition

For Skyrim 1.5.97, 1.6.1170 or 1.7.104 on Windows, install the matching [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444). Disable SkyrimOpenshock to avoid conflicts.

## How to build

Install Visual Studio 2022 with C++ tools, Git, CMake 3.24+, Ninja and vcpkg. If you installed vcpkg separately, set `VCPKG_ROOT` to its folder. In PowerShell, run `.\package.ps1` from this folder.

## How to run

Importing this build can replace the published 0.1.1 package in Fuck Any Game.

1. Install the ZIP from `dist` with your mod manager. Check for `Data/SKSE/Plugins/SexMods.dll`.
2. In Fuck Any Game, use **Library → Import** to open the `.anymod` from `dist`.
3. Choose **Library → New**, select Skyrim Special Edition, then choose **Game mod**.
4. Launch Skyrim through SKSE and jump on foot. Check **Signals → Events** for a recent `jump` event.

Pausing, loading or dying resets all variables to zero.

*AI assisted.* [Third-party notices](THIRD-PARTY-NOTICES.txt)

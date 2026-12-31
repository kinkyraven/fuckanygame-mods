# Skyrim Special Edition

For Skyrim 1.5.97, 1.6.1170 or 1.7.104 on Windows, install the matching [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444). Disable SkyrimOpenshock to avoid conflicts.

Optional, read automatically when installed:

- SexLab or SexLab P+: what touches you, whether you give or receive, thrust depth and speed, enjoyment and orgasms. P+ measures vaginal and anal contact. Classic SexLab only tags each animation, so a mistagged animation is wrong here too.
- SexLab Aroused, or OSL Aroused: your arousal.
- Devious Devices: vibration and its strength, plugs, piercings, shocks, edging and orgasms.

## How to build

Install Visual Studio 2022 with C++ tools, Git, CMake 3.24+, Ninja and vcpkg. If you installed vcpkg separately, set `VCPKG_ROOT` to its folder. In PowerShell, run `.\package.ps1` from this folder.

## How to run

Importing this build can replace the published package in Fuck Any Game.

1. Install the ZIP from `dist` with your mod manager. Check for `Data/SKSE/Plugins/SexMods.dll`.
2. In Fuck Any Game, use **Library → Import** to open the `.anymod` from `dist`.
3. Choose **Library → New**, select Skyrim Special Edition, then choose **Game mod**.
4. Launch Skyrim through SKSE and jump on foot. Check **Signals → Events** for a recent `jump` event.
5. With SexLab, start a scene. `sex` should read 1, and `thrust_depth` should rise and fall with the animation.
6. Hold a spell. `casting` should read 1 until you let go, and `cast` should fire as it goes off.
7. Ride a horse. `riding` should read 1 only while it moves, and `ride_bounce` should follow its stride.

Whips, crops, floggers, paddles and canes are recognised by their English names. `sexlab_stages` stays 0 with P+. `hit_back` is the side of the last hit, until the next one. `crit` fires only when a critical strike hits you. In the base game only some enemies have the perks for it, at 10 to 20% a hit.

Pausing, loading or dying resets all variables to zero.

*AI assisted.* [Third-party notices](THIRD-PARTY-NOTICES.txt)

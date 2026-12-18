# SexMods for Skyrim SE

An SKSE plugin that tells Fuck Any Game (FAG) what happens to the player, for Mod mode. One DLL for Skyrim 1.5.97, 1.6.1170 and 1.7.104.

## Install

**Requires** · [SKSE](https://skse.silverlock.org/) + [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444)

**Fuck Any Game** → Mod mode → Game mod → Install

[.anymod](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.anymod) · [Manual ZIP](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.zip) · [SHA-256](../../SHA256SUMS)

## Source

| Path | What |
|---|---|
| `src/Rules.hpp`, `src/Rules.cpp` | Facts in, protocol lines out. Pure C++ on an injected clock, with every tuning constant at the top of `Rules.hpp` |
| `src/Plugin.cpp` | The game side: the health damage hook, event sinks and the 100 ms task |
| `src/OptionalMods.cpp`, `src/OptionalEvents.hpp` | Player-only SexLab and Devious Devices state, callback ordering, and stale-event rejection |
| `src/HitDataMatch.hpp` | Consumes each physical hit signature once, so retained hit data cannot classify a second health drop |
| `src/Sender.cpp` | Starts `sdk/cpp/fag_stim.hpp`, the UDP sender shared with the Cyberpunk mod |
| `tests/rules_test.cpp` | Movement, damage and healing |
| `tests/optional_events_test.cpp` | Optional callback parsing, controller changes, resets, and expiry |
| `tests/golden-lines.txt` | Every line the mod sends. The C++ tests produce it and FAG's parser test reads it |
| `mod.json` | The package manifest, and the one place the version is written |

## Build and test

From `mods/skyrim-se`

### Test

```powershell
.\test.ps1
```

Builds `rules_test`, `optional_events_test`, and `fag_stim_test` into `target\skyrim-se\tests` and runs them. It needs VS 2022 Build Tools (C++ workload, with its CMake and Ninja) and nothing else: no vcpkg, no CommonLibSSE-NG.

After changing a line the mod sends, `target\skyrim-se\tests\rules_test.exe --print-golden` prints the new contents for `tests/golden-lines.txt`.

### Package

```powershell
.\package.ps1
```

Builds `SexMods.dll` (Release, static CRT) in `target\skyrim-se\build` and writes:

- `dist\skyrim-se-<version>.anymod`: `mod.json`, `SexMods.dll`, and `LICENSE`, for FAG's installer
- `dist\skyrim-se-<version>.zip`: `Data/SKSE/Plugins/SexMods.dll` and `Data/SKSE/Plugins/SexMods/LICENSE`, for mod managers

It also needs the vcpkg component of the Build Tools (or `VCPKG_ROOT` pointing at a vcpkg clone) and network access the first time: vcpkg builds spdlog, rapidcsv and DirectXTK for `x64-windows-static`, and CMake fetches CommonLibSSE-NG v12.0.0 at commit `a66dd55`. The first build compiles all of CommonLib and takes several minutes.

In Windows PowerShell 5.1, don't redirect the scripts' error stream from inside PowerShell (`*>` or `2>&1`). CMake prints to it, and PowerShell turns that into a failure.

## Debug log

Start the game with the environment variable `SEXMODS_DEBUG` set and `SexMods.log` (next to the other SKSE logs) records every health drop with the `HitData` it was matched against, and the bone nearest to each hit position.

## Use SexLab and Devious Devices

Install and configure SexLab Framework or Devious Devices with your mod manager first. SexMods installs neither framework and works when both are absent. It observes existing scenes and vibration; use the game mods to start them.

In FAG, select Skyrim, choose Mod mode, and install SexMods from the mod card. Enable the **SexLab** or **Devious Devices** tag in the profile. Set your device's Pleasure min and max before starting playback. Turning either tag off silences that source.

SexLab player scenes produce thrust pleasure after their first stage starts. Animation stage estimates intensity from 25 to 100 and rhythm from 0.5 to 2 Hz. The plugin cannot measure actual thrust tempo or infer the player's anatomy, so the route is Whole body. NPC-only scenes remain silent. Scene end, player removal, menus, and loading stop output.

Devious Devices player vibration produces Whole body pleasure at intensity 50. The framework's faction rank stores duration, so the plugin does not use it as strength. Your device limits determine the resulting output.

The verified API reference is SexLab 1.66d and Devious Devices NG 0.4.3. SexLab's author binaries explicitly list Skyrim 1.7.104 compatibility and require PapyrusUtil API 48 or later. Older framework variants need separate in-game checks. These integrations have compiled and passed software tests; real framework playback is pending.

## Licence

KinkyRaven's mod source is [MIT](LICENSE). The plugin links CommonLibSSE-NG.
See [third-party notices](THIRD-PARTY-NOTICES.txt) for the GPL-3.0-or-later
terms, exceptions and dependency credits.

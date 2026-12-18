# SexMods for Cyberpunk 2077

This RED4ext plugin sends Cyberpunk 2077 events to FAG's Mod mode over UDP to `127.0.0.1:42425`. It targets patch 2.31 and requires RED4ext and redscript.

## Install

**Requires** · [RED4ext](https://github.com/WopsS/RED4ext/releases) + [redscript](https://github.com/jac3km4/redscript/releases)

**Fuck Any Game** → Mod mode → Game mod → Install

[.anymod](https://fuckanygamecdn.kinkyraven.com/mods/cyberpunk-2077-0.1.1.anymod) · [Manual ZIP](https://fuckanygamecdn.kinkyraven.com/mods/cyberpunk-2077-0.1.1.zip) · [SHA-256](../../SHA256SUMS)

## Signals

Movement, shots, damage dealt, and kills share one pleasure stream. Each shot adds 15 heat points before decay, including shots that miss. Movement and the combat floor can mask the immediate change in intensity. The shot listener uses the game's `UI_ActiveWeaponData.ShootEvent`, also used by CDPR's own shot-count prerequisite.

Incoming hits send pain to `head`, `chest`, `belly`, `arms`, `hands`, or `legs` from the game's hit reaction zone metadata. Rear torso hits use `back`. Missing or unknown zones, explosions, falls, and quickhacks use `body`. Front hits retain `toward=genitals` and rear hits retain `toward=anus`. Fuck Any Game filters devices by location and applies that direction as an e-stim contact bias.

Mapped hits also send a region tag such as `head_hit` or `legs_hit`. Set each tag's boost in Fuck Any Game's Mod profile. Fuck Any Game applies the boost only to matching hits and enforces the device's configured ceiling. All tags default to zero boost, and the mod never sends a boost amount.

Burning, electrocuted, poisoned, and bleeding effects each have a pain stream. Healing and special boosts use the `boosts` tag, so FAG's Play as setting can turn them into pleasure or turn them off.

Damage changes hit intensity only from 80 to 100. Each device's Pain minimum, maximum, and on/off controls determine its output in FAG. The plugin never sends `boost` or changes those limits.

## Build and test

Use Visual Studio 2022 Build Tools with the x64 C++ tools, CMake, and Ninja. Run these commands from the repository root:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File mods/cyberpunk-2077/test.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File mods/cyberpunk-2077/package.ps1
```

The C++ tests need no game or SDK dependencies. The package build fetches RED4ext.SDK at `ad7277714ad30d6885d7050c5ba24fa0102f6920` and RedLib at `6822105d15d1b8bd1e6aae5e57827835e585cfe8`. It builds a C++20 DLL with a static CRT. Downloads and intermediate files go into `target/cyberpunk-2077`.

The archives are `mods/cyberpunk-2077/dist/cyberpunk-2077-0.1.1.anymod` for FAG's installer and `cyberpunk-2077-0.1.1.zip` for manual installation or a mod manager. Neither build script writes the game folder. Both archives include the licence and dependency notices.

## Check scripts without starting the game

Download the Windows `redscript-cli.exe` from the author's [redscript 0.5.31 release](https://github.com/jac3km4/redscript/releases/tag/v0.5.31) into `target/cyberpunk-2077`. The check script verifies its SHA256, copies the supplied vanilla cache into `target`, then compiles and lints against that copy:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File mods/cyberpunk-2077/check-scripts.ps1 -VanillaCache "C:/Program Files (x86)/Steam/steamapps/common/Cyberpunk 2077/r6/cache/final.redscripts"
```

The compiler SHA256 is `cdcbed2e0c943322bbcbbac4a9c62ef29adc5620e4b0934f0d2a31a8282b5b62`. A successful check verifies script types and wrapped method signatures. It does not verify that the game dispatches each callback in every gameplay state.

## Install from source

Close Cyberpunk, then run the setup script from the repository root:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File mods/cyberpunk-2077/install.ps1 -GameRoot "C:/Program Files (x86)/Steam/steamapps/common/Cyberpunk 2077"
```

The script fetches [RED4ext 1.30.0](https://github.com/wopss/RED4ext/releases/tag/v1.30.0), [redscript 0.5.31](https://github.com/jac3km4/redscript/releases/tag/v0.5.31), and the script-check compiler. It verifies each author's release SHA256, checks the scripts, builds the plugin, and installs all three. Existing files and the original script cache are backed up under `target/cyberpunk-2077/installs/<timestamp>`. Each run saves a receipt with installed file hashes. Copy failures restore the files written by that run.

Import the generated `.anymod` in FAG to register this local build, then create a Cyberpunk Mod mode profile. FAG's installer can also install the package when the loaders are already present. The manifest checks `red4ext/RED4ext.dll` and `engine/tools/scc_lib.dll`. For a manual install, extract the `.zip` into the game root.

The DLL and scripts go into `red4ext/plugins/SexMods`. Start a Mod mode profile for Cyberpunk in FAG, then launch the game. Check `red4ext/logs` and `r6/logs/redscript_rCURRENT.log` for plugin and script errors. FAG's connection dialog should show the `cyberpunk-2077` feed and the declared tags.

The DLL declares runtime independence so the loader does not reject it solely for a changed executable version. Its APIs and scripts have only been checked against 2.31. Future patch compatibility remains unverified.

## Stopping and timing

`SexModsFrame(active)` reports game-thread activity through a `DelayCallbackNextFrame` callback. Full state reports remain every 250 ms. Menu and photo-mode listeners, tutorial pause, death, and detach close the gate immediately. Status changes request a state report on the next frame.

The C++ deadline worker sends merged hits after 8 ms, keeps them at least 50 ms apart, and stops all output after 250 ms without a game-frame call. It clears pending hits, heat, movement, and status state before accepting a fresh state report. The worker never reads game objects or refreshes streams. The SDK heartbeat declares the game and tags every two seconds without extending stimuli.

Only hits inside one 8 ms group add their damage. Each group finishes accumulating before it competes with the strongest group waiting for the 50 ms cooldown. Unrelated groups are not summed. This matches the Skyrim implementation and avoids a larger hit produced by cooldown bookkeeping.

Startup creates the worker threads before adding scripts or publishing RTTI callbacks. A script refusal or earlier failure stops the bridge and allows the loader to unload it. If callback publication itself fails, the bridge stops but the DLL remains loaded because the RTTI API cannot remove callbacks. The package build tests these branches with the actual entry point and inert bridge and RTTI implementations.

On unload, the SDK discards queued stimuli and sends a final `~stop` from its worker before closing the socket.

Low-hit output is disabled until the 100-hit calibration is completed. Debug logging records the hit region, facing, and height. The pure rules tests exercise the proposed low band separately. Production does not send `genitals`, `anus`, or `groin_hit` from uncalibrated heights. Anatomical hit-zone mapping works independently of that calibration.

## Acceptance still required

The nine-tag heartbeat and native gameplay dispatch remain unverified in game. Device output has not been verified on physical hardware.

## Licence

[MIT](LICENSE) · [Third-party notices](THIRD-PARTY-NOTICES.txt)

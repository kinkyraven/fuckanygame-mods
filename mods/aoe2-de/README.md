# Age of Empires II DE

Windows Steam edition. Experimental. Requires a Fuck Any Game build with profile routing.

## Multiplayer

1. Extract the ZIP outside the game folder. In Fuck Any Game, enable **Settings → Overlay → No hooks, no overlay** and restart the app.
2. Import `feg-aoe2.anymod` and `aoe2-de-vibrator.anygame` via **Library → Import**.
3. Start **AoE2 DE Vibrator** with devices disconnected for the first test. Enable **Record Game** in the lobby. Builds that recognise this companion start it on Play and close it on Stop.
4. If prompted to start the companion manually, or on older builds, run `feg-aoe2.exe` yourself. Only run downloads you trust. Ctrl+C stops a manual launch.
5. Keep AoE in the foreground. Check **Connect** for `active=1` and a changing `pace`. Assign the vibrator in Fuck Any Game when ready.

The companion follows the newest growing `MP Replay … (n).aoe2record` under `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\savegame`. It matches the recording's player number to the filename. It sends local signals to 127.0.0.1 on UDP port 42425. No game process memory, input automation or game file changes are required.

Orders change the speed of the underlying vibration. Net resource gains, villager queues and construction add short pulses. Research and age advance orders fade more slowly. Other unit queues, patrol, attack move, attack ground and market trades have separate responses. Commands are orders, not confirmations of completion. A regular right-click counts as an order even when targeting an enemy.

Game recording writes can delay or group events. Output stops on focus loss, resignation, end of recording or seven seconds without advancing game time. Old events are discarded. Check lobby and competition rules before use.

## Unit deaths

**Shocker is off by default.** Test `unit_death` with devices disconnected before assigning and enabling Shocker. The default pulse uses 10% of the assigned route for 300 ms. Further events during the five-second cooldown are discarded.

On standard maps, Windows OCR reads the population fraction in the top-left HUD. A drop of exactly one across stable readings counts as a death. Larger drops are ignored. A single deletion, conversion or OCR mistake can trigger a pulse. Simultaneous training can hide a death. Changed housing capacity, missing readings or focus loss reset the comparison. Keep the default HUD visible. No screenshots are saved or sent.

For game-reported casualties, host a custom multiplayer lobby with recording on.

1. With AoE closed, copy the included `FEG AoE2` folder to `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\mods\local\`. Enable it under **Mods** and restart AoE.
2. Select **FEG Arabia**, **FEG Arena** or **FEG Black Forest** as a custom map. The lobby uses the game's map and a shared XS script. Tell players the map writes aggregate unit losses for each player to a local `.xsdat` file. Other players do not need Fuck Any Game.
3. The companion reads only your slot. Once it detects the map counters, it stops reading the HUD for the rest of that match.

The map counts kills by other players or Gaia. Simultaneous confirmed losses produce one pulse. Missing or stale counters suppress the event. A final loss at defeat can be missed.

To remove, close the companion, remove the profile and signals in Fuck Any Game, then remove the local `FEG AoE2` folder.

## Build

Run `python mods/aoe2-de/package.py` on Windows with Python 3, the Windows SDK and the .NET Framework 4.x compiler. Output is under `mods/aoe2-de/dist`. Run `dist\tests.exe "path to savegame"` from this mod folder to audit recordings without sending signals.

References include the [DE recording format](https://github.com/happyleavesaoc/aoc-mgz/tree/master/mgz/fast), [XS reference](https://www.forgottenempires.net/age-of-empires-ii-definitive-edition/xs-scripting-in-age-of-empires-ii-definitive-edition) and [player loss counters](https://ugc.aoe2.rocks/general/resources/resources/#326-kills-by-p1).

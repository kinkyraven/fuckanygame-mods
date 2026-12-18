# Age of Empires II DE setup notes

## Use game-reported deaths

Host a recorded multiplayer match on one of the included maps. Other players don't need Fuck Any Game.

1. Close AoE. Copy the `FEG AoE2` folder from the ZIP into `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\mods\local\`. Replace `<id>` with your numbered player folder.
2. Enable **FEG AoE2** under **Mods** and restart AoE.
3. Choose **FEG Arabia**, **FEG Arena** or **FEG Black Forest**. Let players know the map saves each player's total losses to a local `.xsdat` file.

The companion reads only your total. Once it detects map counters, it stops reading the HUD for that match. Kills by other players or Gaia count. Stale counters are ignored. Defeat can hide the final loss.

## Troubleshooting

- **No signals?** Check **Connect** for `active=1`. The companion needs a growing multiplayer recording in `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\savegame` and AoE in the foreground.
- **Delayed events?** Recordings can batch orders. Events report orders when issued, before completion. Repeated events in one update include a count, e.g. `!build=2`. The match becomes inactive after seven seconds without advancing game time.
- **Missed deaths?** On standard maps, keep the default population counter visible. Windows OCR looks for a drop of exactly one between stable readings. A housing limit change, unreadable counter or focus change resets the comparison. Training a unit at the same time can hide a loss.

## Privacy and removal

The companion sends your signals to Fuck Any Game on this computer over UDP at `127.0.0.1:42425`. It doesn't save or send screenshots, read game memory or control your inputs. Check your lobby or tournament rules before playing.

**Stop** closes a companion started by the app. For a manual launch, press **Ctrl+C** in the companion window. To uninstall, remove the mod and profile in Fuck Any Game and delete the optional local `FEG AoE2` folder.

## Build

On Windows, install Python 3, the Windows SDK and the .NET Framework 4.x compiler. From the repository root, run `python mods/aoe2-de/package.py`. The `.anymod` and ZIP go into `mods/aoe2-de/dist`.

For reproducible binaries, run the build in a Visual Studio 2022 Developer PowerShell with the same compiler and Windows SDK.

To check recordings without sending signals, run `mods\aoe2-de\dist\tests.exe "path to savegame"`.

[Recording format](https://github.com/happyleavesaoc/aoc-mgz/tree/master/mgz/fast), [XS reference](https://www.forgottenempires.net/age-of-empires-ii-definitive-edition/xs-scripting-in-age-of-empires-ii-definitive-edition), [loss counters](https://ugc.aoe2.rocks/general/resources/resources/#326-kills-by-p1)

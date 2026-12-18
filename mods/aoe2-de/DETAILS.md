# Age of Empires II DE setup notes

## Use game-reported deaths

Host a recorded multiplayer match on one of the included maps. Other players don't need Fuck Any Game.

1. Close AoE. Copy the `FEG AoE2` folder from the ZIP into `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\mods\local\`. Replace `<id>` with your numbered player folder.
2. Enable **FEG AoE2** under **Mods** and restart AoE.
3. Choose **FEG Arabia**, **FEG Arena** or **FEG Black Forest**. Let players know the map saves each player's total losses to a local `.xsdat` file.

The companion reads only your total. Once it detects the map counters, it stops reading the HUD for that match. Kills by other players or Gaia count. Simultaneous losses give one pulse. Stale counters suppress pulses, and the last loss at defeat can be missed.

## Troubleshooting

- **No vibration?** Use a Fuck Any Game build with profile routing. Check **Connect** for `active=1`. The companion needs a growing multiplayer recording in `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\savegame` and AoE in the foreground.
- **Delayed responses?** The game can write several orders at once. Responses follow orders, so a research pulse starts when you queue the upgrade. Output stops after seven seconds without advancing game time.
- **Missed deaths?** On standard maps, keep the default population counter visible. Windows OCR needs two matching readings. A housing limit change, unreadable counter or focus change resets the comparison. Training a unit at the same time can hide a loss.
- **Shocker settings** start at 10% of the assigned route for 300 ms. Events during the five-second cooldown are discarded.

## Privacy and removal

The companion sends your signals to Fuck Any Game on this computer over UDP at `127.0.0.1:42425`. It doesn't save or send screenshots, read game memory or control your inputs. Check your lobby or tournament rules before playing.

**Stop** closes a companion started by the app. For a manual launch, press **Ctrl+C** in the companion window. To uninstall, remove the mod and profile in Fuck Any Game and delete the optional local `FEG AoE2` folder.

## Build

On Windows, install Python 3, the Windows SDK and the .NET Framework 4.x compiler. From the repository root, run `python mods/aoe2-de/package.py`. The ZIP goes into `mods/aoe2-de/dist`.

To check recordings without sending signals, run `mods\aoe2-de\dist\tests.exe "path to savegame"`.

[Recording format](https://github.com/happyleavesaoc/aoc-mgz/tree/master/mgz/fast), [XS reference](https://www.forgottenempires.net/age-of-empires-ii-definitive-edition/xs-scripting-in-age-of-empires-ii-definitive-edition), [loss counters](https://ugc.aoe2.rocks/general/resources/resources/#326-kills-by-p1)

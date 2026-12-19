# Age of Empires II DE setup notes

## Use game-reported deaths

Host a recorded multiplayer match on an included map. Other players don't need Fuck Any Game.

1. Close AoE. Copy the ZIP's `FEG AoE2` folder into `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\mods\local\`. Use your numbered player folder for `<id>`.
2. Enable **FEG AoE2** under **Mods** and restart AoE.
3. Choose **FEG Arabia**, **FEG Arena** or **FEG Black Forest**. Tell players the map saves each player's total losses to a local `.xsdat` file.

The companion reads your total and stops checking the HUD for that match. Kills by other players or Gaia count. The companion ignores stale counters and can miss the final loss on defeat.

## Troubleshooting

- **No signals?** Check for `Playing` in the companion window. Keep AoE in front and check that an `MP Replay *.aoe2record` file is growing in `%USERPROFILE%\Games\Age of Empires 2 DE\<id>\savegame`.
- **Delayed events?** Recordings can group orders. For example, `!build=2` means two orders, even if neither building is complete. After seven seconds without advancing game time, `active` drops to `0`.
- **Missed deaths?** On standard maps, keep the default population counter visible. Windows OCR looks for a drop of one between stable readings. A changed housing limit, unreadable counter or lost focus resets the comparison. Training a unit can mask a loss.

## Privacy and removal

The companion sends signals to `127.0.0.1:42425` over UDP. It doesn't store or send screenshots, read game memory or control inputs. Check your lobby or tournament rules before playing.

**Stop** closes a companion started by Fuck Any Game. For a manual launch, press **Ctrl+C**. To uninstall, remove the mod and profile in Fuck Any Game and delete the optional local `FEG AoE2` folder.

## Build

Follow the [build instructions](README.md#how-to-build). For reproducible binaries, use Visual Studio 2022 Developer PowerShell with the same compiler and Windows SDK.

To check recordings without sending signals, run `.\dist\tests.exe "path to savegame"` from the source folder.

[Recording format](https://github.com/happyleavesaoc/aoc-mgz/tree/master/mgz/fast) · [XS reference](https://www.forgottenempires.net/age-of-empires-ii-definitive-edition/xs-scripting-in-age-of-empires-ii-definitive-edition) · [Loss counters](https://ugc.aoe2.rocks/general/resources/resources/#326-kills-by-p1)

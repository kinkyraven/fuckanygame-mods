# Age of Empires II DE

The companion reads recorded multiplayer matches on Steam for Windows. If you have the ZIP, extract it and [skip the build](#how-to-run).

## How to build

Install Python 3, the Windows SDK and the .NET Framework 4.x compiler. Run `python package.py` in this folder. The files go into `dist`.

## How to run

1. Restart Fuck Any Game. Use **Library → Import** to open `feg-aoe2.anymod`.
2. Choose **Library → New**, select Age of Empires II DE, then choose **Game mod**.
3. Run `feg-aoe2.exe` from the ZIP or `companion.exe` under **Show files**. Enable **Record Game** in the multiplayer lobby and start the match.
4. Keep AoE in front and queue a villager. Check **Signals → Events** for a recent `villager` event.

`active` is `1` only during play. Standard maps estimate unit deaths. [Custom maps](DETAILS.md) report actual losses.

Press **Ctrl+C** to stop the companion.

*AI assisted.*

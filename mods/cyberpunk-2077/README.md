# Cyberpunk 2077

For patch 2.31 on Windows, install [RED4ext](https://github.com/WopsS/RED4ext/releases) and [redscript](https://github.com/jac3km4/redscript/releases).

## How to build

Install Visual Studio 2022 with C++ tools, Git, CMake 3.24+ and Ninja. In PowerShell, run `.\package.ps1` from this folder.

## How to run

Importing this build can replace the published 0.1.1 package in Fuck Any Game.

1. Close Cyberpunk. Extract the ZIP from `dist` into the game folder containing `bin`. Check for `red4ext/plugins/SexMods/SexMods.dll`.
2. In Fuck Any Game, use **Library → Import** to open the `.anymod` from `dist`.
3. Choose **Library → New**, select Cyberpunk 2077, then choose **Game mod**.
4. Launch the game and fire once. Check **Signals → Events** for a recent `shot` event.

Pausing resets all variables to zero. Damage events report the fraction of maximum health lost.

*AI assisted.* [Third-party notices](THIRD-PARTY-NOTICES.txt)

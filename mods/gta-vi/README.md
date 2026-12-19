# GTA VI

Single player only. Use game version 1.0.2.1 on Windows x64 with VODKA.

## How to build

Install Visual Studio 2022 with C++ tools, Rust MSVC, CMake 3.24+ and Python 3.11+. Run `python package.py` in this folder.

## How to run

1. Close the game. Install [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2) and its loader beside `vodka.exe`.
2. Extract `dist/gta-vi-0.1.0.zip` into the VODKA folder. Disable older senders. Enable the new DLL and ASI in VODKA.
3. In Fuck Any Game, use **Library → Import** to open `dist/fuckanygame-GTAVIBootleg.anymod`.
4. Choose **Library → New**, select GTA VI, then choose **Game mod**.
5. Launch the game and enter a vehicle. Check **Signals → Events** for a recent `vehicle_enter` event.

Controller rumble capture requires ViGEmBus.

*AI assisted.* [Rumble notices](rumble/THIRD-PARTY.txt)

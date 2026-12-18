# GTA VI

**Single player only.** Windows x64, game version 1.0.2.1, VODKA and [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2).

The mod sends [game data](mod.json) to Fuck Any Game over local UDP. Optional controller rumble capture requires ViGEmBus.

1. [Build the mod](#build). Close the game and install VISE beside `vodka.exe`.
2. In Fuck Any Game, use **Library → Import** to install `mods/gta-vi/dist/fuckanygame-GTAVIBootleg.anymod` beside `vodka.exe`. For manual installation, extract `gta-vi-0.1.0.zip` there instead.
3. In VODKA, disable older senders, enable the DLL and ASI, then launch the game.
4. Create a profile in Fuck Any Game. Set device responses, intensities and cooldowns there.

Require `active` for output and reset on `respawn`. Check assignments and limits before **Start**.

## Build

With VS 2022 C++, Rust MSVC, CMake 3.24+ and Python 3.11+, run `python -B mods/gta-vi/package.py`.

AI assisted. [MIT](LICENSE), [Rumble notices](rumble/THIRD-PARTY.txt)

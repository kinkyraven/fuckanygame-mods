# GTA VI

**Single player only.** Windows x64, game version 1.0.2.1, VODKA and [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2).

**Health** speeds up as health drops. **Wanted** also boosts each new star.

1. [Build the mod](#build). Close the game and install VISE beside `vodka.exe`.
2. Unzip `mods/gta-vi/dist/gta-vi-0.1.0.zip` there. Keep the `mods` and `plugins` folders intact.
3. In Fuck Any Game, use **Library → Import** to pick a profile from `mods/gta-vi/dist/profiles`.
4. In VODKA, disable older senders, enable the DLL and ASI, then launch the game.

OpenShock and Beautiful Estim start off. Check assignments and limits before **Start**.

## Build

With VS 2022 C++, Rust MSVC, CMake 3.24+ and Python 3.11+, run `python -B mods/gta-vi/package.py`.

[Signals](mod.json), [MIT](LICENSE), [Rumble notices](rumble/THIRD-PARTY.txt)

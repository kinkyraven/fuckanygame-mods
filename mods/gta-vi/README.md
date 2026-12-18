# GTA VI

**Source only.** Windows x64, single player 1.0.2.1, VODKA and [VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2).

## Build

VS 2022 C++ · Rust MSVC · CMake 3.24+ · Python 3.11+

```powershell
python -B mods/gta-vi/package.py
```

## Install

1. Close the game. Install VISE beside `vodka.exe`.
2. Extract `mods/gta-vi/dist/gta-vi-0.1.0.zip` beside `vodka.exe`, preserving the `mods` and `plugins` folders.
3. Use **Library → Import** for a `.anygame` file from `mods/gta-vi/dist/profiles`.
4. Enable the DLL and ASI in VODKA. Disable older GTA VI senders. Launch through VODKA, then select your profile under **Games → Grand Theft Auto VI**.

**Health** increases speed as health drops. **Wanted** adds a boost for new stars. OpenShock and Beautiful Estim start off. Review assignments and limits before **Start**.

[Signals](mod.json) · [MIT](LICENSE) · [Rumble notices](rumble/THIRD-PARTY.txt)

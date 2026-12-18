# Skyrim Special Edition

Supports 1.5.97, 1.6.1170 and 1.7.104.

1. Install [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) for your game version.
2. Install the mod through Fuck Any Game or your mod manager.
3. Launch Skyrim through SKSE.

Download the published 0.1.1 build (direct responses) as an [.anymod](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.anymod) or [mod manager ZIP](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.zip)

This source build sends game data only. Configure responses, intensity and cooldowns in your Fuck Any Game profile.

- Pausing, loading, death or a stalled game clears all variables, including `active`.
- `speed` reports unmounted movement in game units per second. `in_combat` is independent.
- `damage` and its matching events report the fraction of maximum health lost. A single hit can also fire `slash`, `front_hit` and `heavy_hit`, for example.
- SexLab reports the player's current stage and stage count. Devious Devices reports whether vibration is active. Both frameworks are optional.

## Build

Windows, VS 2022 C++, CMake, Ninja and vcpkg

```powershell
.\mods\skyrim-se\test.ps1
.\mods\skyrim-se\package.ps1
```

AI assisted. [MIT source](LICENSE), [CommonLibSSE-NG GPL terms and notices](THIRD-PARTY-NOTICES.txt)

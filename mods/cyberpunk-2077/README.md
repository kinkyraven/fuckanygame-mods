# Cyberpunk 2077

1. Install [RED4ext](https://github.com/WopsS/RED4ext/releases) and [redscript](https://github.com/jac3km4/redscript/releases) for patch 2.31.
2. [Build the mod](#build) and import the `.anymod` from `dist` in Fuck Any Game under **Library → Import**.
3. Install the mod and configure responses and cooldowns in your Cyberpunk profile.

The mod reports movement, combat, hits, status effects and boosts. Damage is a fraction of the affected character's maximum health. Low-hit detection is off.

FAG accepts one event per name every 100 ms. Pausing sends zeroes for all variables, so rules that track changes can fire on pause or resume.

In-game testing is pending.

## Build

Windows, VS 2022 C++, CMake and Ninja

```powershell
.\mods\cyberpunk-2077\test.ps1
.\mods\cyberpunk-2077\package.ps1
```

[Script checks](check-scripts.ps1), [MIT](LICENSE), [Third-party notices](THIRD-PARTY-NOTICES.txt)

AI assisted.

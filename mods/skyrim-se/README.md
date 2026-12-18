# Skyrim Special Edition

Supports 1.5.97, 1.6.1170 and 1.7.104.

1. Install [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) for your game version.
2. In Fuck Any Game, choose **Games → Skyrim SE → New profile → Mod responses → Install**.
3. Launch Skyrim through SKSE.

[Download .anymod](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.anymod) or [mod manager ZIP](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.zip)

Movement, combat and damage work out of the box. For SexLab or Devious Devices, install the framework and enable its tag in **Mod responses**.

## Build

Windows, VS 2022 C++, CMake, Ninja and vcpkg

```powershell
.\mods\skyrim-se\test.ps1
.\mods\skyrim-se\package.ps1
```

[MIT source](LICENSE), [CommonLibSSE-NG GPL terms and notices](THIRD-PARTY-NOTICES.txt)

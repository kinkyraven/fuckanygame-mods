# Skyrim Special Edition

**Games → Skyrim SE → New profile → Mod responses → Install**

Install [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) for your game version first. Supports 1.5.97, 1.6.1170 and 1.7.104. Launch through SKSE.

[.anymod](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.anymod) · [Mod manager ZIP](https://fuckanygamecdn.kinkyraven.com/mods/skyrim-se-0.1.1.zip)

Movement, combat and damage work independently of SexLab and Devious Devices. For either integration, install the framework separately and enable its tag in **Mod responses**.

## Build

Windows · VS 2022 C++ · CMake · Ninja · vcpkg

```powershell
.\mods\skyrim-se\test.ps1
.\mods\skyrim-se\package.ps1
```

[MIT source](LICENSE) · [CommonLibSSE-NG GPL terms, exceptions and other notices](THIRD-PARTY-NOTICES.txt)

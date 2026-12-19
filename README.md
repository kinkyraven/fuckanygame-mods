# Fuck Any Game mods

[Add support to your app](docs/mod-development.md#connect-your-app) · [Mod an existing game](docs/mod-development.md#mod-an-existing-game) · [Package a mod](docs/mod-development.md#package-the-mod) · [Contribute](CONTRIBUTING.md)

## Use a mod

These Windows builds send game data to your profile. Older downloads may include a profile or control responses directly.

| Setup | Build in the mod folder | You'll need |
| --- | --- | --- |
| [Age of Empires II DE](mods/aoe2-de) | [`python package.py`](mods/aoe2-de#how-to-build) | Steam with **Record Game** enabled |
| [Cyberpunk 2077](mods/cyberpunk-2077) | [`.\package.ps1`](mods/cyberpunk-2077#how-to-build) | [RED4ext](https://github.com/WopsS/RED4ext/releases) and [redscript](https://github.com/jac3km4/redscript/releases) |
| [Deadlock](mods/deadlock) | [`python package.py`](mods/deadlock#how-to-build) | Steam, HUD add-on and companion |
| [GTA VI](mods/gta-vi) | [`python package.py`](mods/gta-vi#how-to-build) | VODKA and [VISE](https://github.com/letilav0/VISE/releases/tag/v0.6.2) |
| [Skyrim SE](mods/skyrim-se) | [`.\package.ps1`](mods/skyrim-se#how-to-build) | [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) |

1. Use **Library → Import** to register the `.anymod` signals.
2. Follow the game's setup guide. If your profile offers **Install** for this build, use it to install the plugin.
3. With playback stopped, check **Signals**. Select **Done** and choose a signal to set its response.

## Testing

All five packages passed validation on Windows 11. Tests cover AoE replays, Cyberpunk and Skyrim signals, and simulated Deadlock and GTA VI inputs. In-game verification is pending.

[C++ SDK](sdk/cpp/fag_stim.hpp) · [Release checksums](SHA256SUMS) · [MIT](LICENSE) · [Skyrim licences](mods/skyrim-se/THIRD-PARTY-NOTICES.txt)

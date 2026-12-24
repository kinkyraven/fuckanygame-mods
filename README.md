# Fuck Any Game mods

These source builds send game data to Fuck Any Game. Earlier downloads may include profiles or control responses directly.

| Game | Build | You'll need |
| --- | --- | --- |
| [Age of Empires II DE](mods/aoe2-de) | [Instructions](mods/aoe2-de/DETAILS.md#build) | Steam on Windows, **Record Game** on |
| [Cyberpunk 2077](mods/cyberpunk-2077) | [Instructions](mods/cyberpunk-2077#build) | [RED4ext](https://github.com/WopsS/RED4ext/releases) and [redscript](https://github.com/jac3km4/redscript/releases) |
| [Deadlock](mods/deadlock) | [Instructions](mods/deadlock#build) | Steam, HUD add-on and companion |
| [Degrees of Lewdity](mods/degrees-of-lewdity) | [Instructions](mods/degrees-of-lewdity#how-to-build) | Your copy of [the game](https://www.vrelnir.com/) |
| [GTA VI](mods/gta-vi) | [Instructions](mods/gta-vi#build) | VODKA and [VISE](https://github.com/letilav0/VISE/releases/tag/v0.6.2) |
| [Skyrim SE](mods/skyrim-se) | [Instructions](mods/skyrim-se#build) | [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) |

Import the `.anymod` under **Library → Import**. Create or edit your profile in Fuck Any Game to set device responses and cooldowns.

## Testing

On Windows 11, the FAG package reader accepted all six mods. AoE passed replay and companion tests, Cyberpunk and Skyrim passed native signal tests, Deadlock and GTA VI passed simulated input tests, and Degrees of Lewdity passed signal tests in vanilla and four modded copies. In-game verification is pending.

[Make a mod](docs/mod-development.md) • [C++ SDK](sdk/cpp) • [Checksums](SHA256SUMS) • [MIT](LICENSE) • [Skyrim licences](mods/skyrim-se/THIRD-PARTY-NOTICES.txt)

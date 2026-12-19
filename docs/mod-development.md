# Add Fuck Any Game support

[Connect your app](#connect-your-app) · [Mod an existing game](#mod-an-existing-game) · [Package the mod](#package-the-mod)

## Connect your app

Your app can send signals directly to Fuck Any Game on the same computer. Players set responses and cooldowns in their profile. No SDK or package is required.

1. Stop playback. In **Library → New**, select your game or enter an app name and choose **New game**.
2. Open **Game mod → Test code**. Copy the slug after `@game`, then select **Back**.
3. Replace `my-game` with that slug throughout. Run this check in PowerShell.

```powershell
$message = @'
@game my-game
@var hp 0 100
@event hit
hp=75
!hit
'@
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:42425/ -Body $message
```

Check **Signals** for `hp` at `75` and **Events** for a recent `hit`. If you see **No such active game**, check the slug.

### Send updates

Start each UTF-8 message with `@game <slug>` on its own line. Use UDP at `127.0.0.1:42425`, WebSocket text at `ws://127.0.0.1:42425/` or HTTP POST as above.

- At startup and every two seconds, send declarations and current values. The feed disconnects after five seconds of silence.
- `@var hp 0 100` sets the health range. Send changes immediately and reset values on pause or exit.
- `@event hit` declares an event. Send `!hit` once per hit or `!hit=3` for three hits in one update.

In Python 3, call `report(hp)` on a timer and `report(hp, hit=True)` on a hit.

```python
import socket

udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

def report(hp, *, hit=False):
	message = f"@game my-game\n@var hp 0 100\n@event hit\nhp={hp}"
	if hit:
		message += "\n!hit"
	udp.sendto(message.encode(), ("127.0.0.1", 42425))

report(75, hit=True)
```

Messages can contain up to 4,096 bytes. Use `[a-z0-9-]` for slugs (64 characters max) and `[a-z0-9_.]` for signal names (48 max). Each game accepts 64 variables, 64 event names and one event per name every 100 ms.

## Mod an existing game

1. Use a supported [plugin API](../mods/cyberpunk-2077/src/Natives.cpp) or write a companion app that reads a [log](../mods/deadlock/src/main.rs) or [replay](../mods/aoe2-de/Companion.cs). Never bypass anti-cheat.
2. [Connect using the game's slug](#connect-your-app). Send variables for current state and events for one-off actions.
3. Trigger an action and check **Signals** for the result. Pause to check that values reset.

For Windows C++20, add [`sdk/cpp`](../sdk/cpp/fag_stim.hpp) to your include path and link `ws2_32`. Create one `HealthFeed` per session. Call `update(100)` on spawn and `update(75, true)` on a hit. The sender repeats the declarations.

```cpp
#include "fag_stim.hpp"

struct HealthFeed {
	fag::SignalSender sender{"my-game", {"@var hp 0 100", "@event hit"}, "hp=0"};
	HealthFeed() { sender.start(); }
	void update(int hp, bool hit = false) {
		sender.send("hp=" + std::to_string(hp) + (hit ? "\n!hit" : ""));
	}
	void onPause() { sender.reset(); }
};
```

## Package the mod

To list signals before the game runs, save this as `mod.json`. Match the sender's slug, signal names and ranges.

```json
{
	"schema": 1,
	"name": "My Game Health",
	"game": "my-game",
	"gameName": "My Game",
	"version": "1.0.0",
	"variables": [{"name": "hp", "min": 0, "max": 100}],
	"events": [{"name": "hit"}]
}
```

For signals only, run `python -m zipfile -c health.anymod mod.json` in the manifest folder.

For an installable plugin, follow the [Cyberpunk manifest](../mods/cyberpunk-2077/mod.json).

- In `files`, map each ZIP `path` to a folder `to` under the game directory. Use forward slashes.
- Set `find.exe` to the executable's path relative to the game directory. List prerequisite files in `requires`.
- Zip the files with `mod.json` at the root. Rename the ZIP to `.anymod`.

After **Library → Import**, reopen **Connect a game mod**. Check **In the library** for the declared signals. **Install** copies plugin files into the game folder for a linked profile.

### Operating systems and game builds

`version` identifies the mod release. [`target`](../mods/skyrim-se/mod.json) restricts installation to an `os` (`windows`, `linux` or `macos`) and optional `gameVersions`. Omit `gameVersions` for all builds on that OS.

The installer reads the Windows executable's version or a text file at `find.versionFile` relative to the game folder. A listed `1.6.1170` matches `1.6.1170.0`. Use four numbers to require a specific revision.

The installer prefers a match. A difference of one in the last number opens a review. Other mismatches and unknown versions require **Attempt Install**. A different OS blocks installation.

Keep shared code under `mods/<mod>/`. Put each variant's manifest and build script in `mods/<mod>/<os>/<game-version>/`. Use `shared` for multiple game builds. Keep `game` and `name` identical across variants.

### Windows companions

Set `target.os` to `windows`. Put `companion.exe`, `README.md`, `LICENSE` and any required extras at the archive root. Leave them out of `files`. Players can open **Show files** for manual setup. [Deadlock](../mods/deadlock/package.py) includes a HUD add-on and requires `-condebug`.

For [managed startup](../mods/aoe2-de/package.py), set `framework` to `Windows companion` and exit when standard input closes with `--managed`. Each game, mod name, version, target and executable SHA-256 needs separate approval. **Stop** closes only companions started by Fuck Any Game.

[Prepare and test a release](../CONTRIBUTING.md#prepare-a-release)

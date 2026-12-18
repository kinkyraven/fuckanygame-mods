# Send game signals to Fuck Any Game

Stop playback. In your game profile, open **Game mod → Connect**.
Replace `elden-ring` with your game's catalog slug, then run this in PowerShell.

```powershell
$message = @'
@game elden-ring
@var hp 0 1000
@event death
hp=420
'@
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:42425/ -Body $message
```

Check that **Connect** shows `hp` at `420`.

## Send updates

Send UTF-8 over UDP, WebSocket or HTTP POST to `127.0.0.1:42425`. Start each message with `@game <slug>`.

| When | What to send |
| --- | --- |
| Every 2 seconds | Repeat the three `@` lines to keep the feed connected. |
| Health changes | `hp=350` |
| The player dies | `!death` once |

## Choosing signals

Send game values and events. Keep profiles, device settings and effect cooldowns in Fuck Any Game. If a single update contains several identical events, send their count as the magnitude, e.g. `!death=3`.

- Limit messages to 4 KB, with up to 64 variables and 64 event names per game. FAG accepts one event per name every 100 ms.
- Repeat declarations every two seconds. The feed expires after five seconds of silence.
- In C++, use `fag::SignalSender` with declarations and reset values for when the game stops.

## Package the mod

1. Adapt `mod.json` for [events](../mods/deadlock/mod.json) or [variables and events](../mods/cyberpunk-2077/mod.json).
2. Zip the declared files with `mod.json` at the root. Rename the ZIP to `.anymod`.
3. **Library → Import** registers signals. **Install** copies files into the game folder.

### Windows companions

Use `"framework": "Windows companion"` in `mod.json`, and set the profile's `mod.name` to the manifest name. Put the standalone `companion.exe` at the root of the `.anymod` archive. Leave it out of `files` so it stays outside the game folder. Include a copy for manual startup in the download.

Desktop builds with companion support check the game, mod name, version and executable SHA-256 against the app's approved releases. Play starts a matching executable with `--managed` and a stdin pipe. Exit when that pipe closes. Stop only closes a process the app started. Other builds of the companion require manual startup.

[AoE II DE example](../mods/aoe2-de), [C++ SDK](../sdk/cpp)

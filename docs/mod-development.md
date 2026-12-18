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

## Direct responses (optional)

**Single hit** for 0.3 seconds

```text
@game elden-ring
~pain.slash location=arms intensity=40 duration=0.3
```

**Start or update** `scene`. Resend before the 5-second timeout.

```text
@game elden-ring
~pleasure.thrust#scene intensity=30 hz=1 ttl=5
```

**Stop** `scene`. Use `~stop` instead of the second line to stop all responses for this game.

```text
@game elden-ring
~pleasure.thrust#scene duration=stop
```

<details>
<summary>Response fields and limits</summary>

| Field | Values |
| --- | --- |
| `intensity` | 0 to 100, required to start |
| `duration` | `start`, `stop` or seconds. Pain 0.1 to 5 seconds, pleasure up to 30. |
| `ttl` | Stream timeout in seconds. Pain 0.5 to 2, pleasure 1 to 60. |
| `hz` | 0.05 to 8 |
| `pain` | slash, pierce, blunt, crush, whip, bite, burn, frost, shock, poison, explosion |
| `pleasure` | touch, stroke, thrust, vibrate, lick, suck, grind |
| `location` | body, head, mouth, neck, chest, nipples, belly, back, arms, hands, groin, genitals, anus, butt, legs, feet, all |

- Messages up to 4 KB. The feed expires after 5 seconds of silence.
- Per game, 64 variables, 64 event names and 32 streams.
- Up to 200 response lines per second, excluding stops.
- Requests with an `Origin` header can only send variables and events.

</details>

## Package the mod

1. Adapt `mod.json` for [signals](../mods/deadlock/mod.json) or [direct responses](../mods/cyberpunk-2077/mod.json).
2. Zip the declared files with `mod.json` at the root. Rename the ZIP to `.anymod`.
3. **Library → Import** registers signals. **Install** copies files into the game folder.

### Windows companions

Use `"framework": "Windows companion"` in `mod.json`, and set the profile's `mod.name` to the manifest name. Put the standalone `companion.exe` at the root of the `.anymod` archive. Leave it out of `files` so it stays outside the game folder. Include a copy for manual startup in the download.

Desktop builds with companion support check the game, mod name, version and executable SHA-256 against the app's approved releases. Play starts a matching executable with `--managed` and a stdin pipe. Exit when that pipe closes. Stop only closes a process the app started. Other builds of the companion require manual startup.

[AoE II DE example](../mods/aoe2-de), [C++ SDK](../sdk/cpp)

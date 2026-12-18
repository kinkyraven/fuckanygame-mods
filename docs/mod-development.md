# Mod development

[Get mods](../README.md) · [C++ SDK](../sdk/cpp) · [Example manifest](../mods/cyberpunk-2077/mod.json)

Send UTF-8 to `127.0.0.1:42425` over UDP, WebSocket or HTTP POST. Start every message with the game's catalog slug. Check **Game mod → Connect** for incoming signals.

## Variables and events

```text
@game elden-ring
@var hp 0 1000
@event death
hp=420
!death
```

Repeat declarations every two seconds. Send values on change and events once. An optional magnitude like `!hit=0.8` scales the response.

- Slugs use `[a-z0-9-]` up to 64 characters. Signal names use `[a-z0-9_.]` up to 48.
- Each message supports 4 KB. Each game supports 64 variables and 64 events.
- Five seconds of silence clears the feed.

## Mod responses

```text
@game elden-ring
@tag crit Critical hit
~pain.slash location=arms intensity=62 duration=0.3 tags=crit
~pleasure.thrust#scene intensity=45 hz=1 ttl=5
~pleasure.thrust#scene duration=stop
~stop
```

Each line above demonstrates a separate action. A numeric duration without a key plays once. Reuse a key to update a stream. Send the full line before its timeout. Heartbeats alone won't refresh it. `~stop` clears all responses for this game.

| Field | Values |
| --- | --- |
| `pain` | slash, pierce, blunt, crush, whip, bite, burn, frost, shock, poison, explosion |
| `pleasure` | touch, stroke, thrust, vibrate, lick, suck, grind |
| `#key` | Up to 48 characters. Defaults to kind, type and location. |
| `intensity` | 0–100, required to start |
| `duration` | Seconds, `start` or `stop`. One-shots last 0.1–5 s for pain and up to 30 s for pleasure. |
| `ttl` | Pain 0.5–2 s (default 2). Pleasure 1–60 s (default 5). |
| `hz` | 0.05–8 |
| `location` | body, head, mouth, neck, chest, nipples, belly, back, arms, hands, groin, genitals, anus, butt, legs, feet, all |
| `toward` | Directional bias. Does not select devices. |
| `tags` | Comma-separated names, up to 16 declared per game |
| `label` | Up to 60 characters. Put it last. |

`body` means unspecified. `all` targets every device. User limits still apply.

Each feed allows 32 streams and 200 stimulus lines per second. Stops bypass the rate limit. Browser requests with an `Origin` header can send variables and events only.

## Package

Zip `mod.json` at the archive root with the files it declares. Rename the ZIP to `.anymod`.

- Match `game`, `variables`, `events` and `tags` to the feed. Set `stimuli` to `true` for direct responses.
- For in-app installation, map each `files[].path` to a destination folder in `to`. Use `find` for game detection, `requires` for dependencies and `conflicts` for incompatible mods.
- Test via **Library → Import**. Import registers signals. **Install** copies files into the game folder.

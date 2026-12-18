# Mod development

Send variables and events for Visual mode, or stimuli for Mod mode, from a
game mod or script.

The app listens on `127.0.0.1:42425` from the moment it boots. One text
protocol on three transports: UDP datagrams, WebSocket text frames
(`ws://127.0.0.1:42425`), and plain HTTP POST. Identical bytes on all three.

## The protocol

A payload is UTF-8, one or more lines (a datagram, a WS text frame, or a POST
body):

```text
@game elden-ring       hello, declares the feed's game slug
@var hp 0 1000         variable declaration with range, idempotent
@event death           event declaration, idempotent
hp=420                 a variable sample
!death                 an event
!hit=0.8               an event with magnitude (0..1, scales pulse depth)
```

Rules:

- Lead every payload with `@game <slug>`. Nothing routes before the hello,
  and repeating it costs nothing against loss or an app restart.
- Names are `[a-z0-9_.]`, max 48 chars, case-folded to lowercase. Slugs are
  `[a-z0-9-]`, max 64.
- Numbers are decimal floats with `.` as the separator.
- A payload starting with `{` is one JSON object instead:
  `{"game": "elden-ring", "vars": {"hp": 420}, "events": [{"name": "hit", "magnitude": 0.8}], "declare": {"vars": {"hp": [0, 1000]}, "events": ["death"]}}`.
- Resend `@game` with your declarations about every 2 s (the heartbeat). This
  keeps the Connected flag and the signals steady while values are not
  changing: a constant hp is still a real hp. Past 5 s of silence every mod
  signal hides.
- Send values on change. Fire events when they happen.
- Unknown or malformed lines drop silently. Max payload 4 KB; at most 64
  variables and 64 events per feed, first-seen wins.
- Send to the literal `127.0.0.1`, never `localhost` (it can resolve to `::1`;
  the listener binds IPv4 loopback only).

## The game slug

Every feed is keyed by the game's catalog slug (`elden-ring`,
`counter-strike-2`, `minecraft-dungeons`). Find yours in the marketplace game
page URL, or check
`GET https://fuckanygame-api.kinkyraven.com/api/v1/games/{slug}` (404 means the
catalog does not know it). Use the exact slug: some games have several rows
(`grand-theft-auto-v-legacy`, `grand-theft-auto-v-enhanced`), and a wrong guess
reads as "No such active game" in the app's connect dialog.

Profiles made from a free-text game name slugify it locally (same grammar, 64
cap), so a mod for an uncatalogued game still matches when it declares the
same slugified name.

## Test without a mod

Shell (macOS, Linux):

```sh
printf '@game elden-ring\nhp=100' | nc -u -w0 127.0.0.1 42425
```

PowerShell (Windows has no nc):

```powershell
$u = New-Object Net.Sockets.UdpClient
$b = [Text.Encoding]::UTF8.GetBytes("@game elden-ring`nhp=100")
$u.Send($b, $b.Length, "127.0.0.1", 42425)
```

Open **Game mod** → **Connect** to check the signal.

## Mod mode

Visual mode reads variables and events. Mod mode reads pain and pleasure
stimuli. A feed can send both on the same port.

To test a hit from a shell:

```sh
printf '@game elden-ring\n~pain.slash location=groin intensity=62 duration=0.3' | nc -u -w0 127.0.0.1 42425
```

To send the same hit from PowerShell:

```powershell
$udp = New-Object Net.Sockets.UdpClient
try {
	$bytes = [Text.Encoding]::UTF8.GetBytes("@game elden-ring`n~pain.slash location=groin intensity=62 duration=0.3")
	$udp.Send($bytes, $bytes.Length, "127.0.0.1", 42425)
} finally {
	$udp.Dispose()
}
```

The connect dialog's Stimuli section shows declarations, incoming stimuli,
and warnings, even without a running session. A hit received before Start
does not play when the session starts.

### Lines and lifecycle

```text
@game elden-ring
@tag groin_hit Groin and butt hits
@tag crit boost=50 Critical hits
~pain.slash location=groin intensity=62 duration=0.3 tags=groin_hit label=Bandit
~pleasure.thrust#scene1 location=groin intensity=83 hz=1 ttl=5
~pleasure.thrust#scene1 intensity=90 hz=1.4
~pleasure.thrust#scene1 duration=stop
~stop
```

The grammar is `~<kind>[.<type>][#<key>]`, followed by space-separated
`name=value` fields, or `~stop`. Put `label` last because it takes the rest
of the line. Names and enum values are case-folded. Unknown fields are ignored.

| Field | Values | Meaning |
|---|---|---|
| kind | `pain`, `pleasure` | Required to start. `damage` and `hurt` mean pain. |
| type | Type table below | Missing or unknown uses the kind's generic recipe. Unknown warns. |
| `#key` | `[a-z0-9_.-]`, up to 48 characters | Explicit stream identity. |
| `location` | Region table below | Defaults to `body`. Unknown uses `body` and warns. `all` reaches every device. |
| `toward` | Region table below | Bias target. Does not decide which devices receive a stimulus. |
| `intensity` | 0 to 100 | Required to start. Routes map it to device strength. |
| `duration` | Seconds, `start`, `stop` | Selects a one-shot, stream, or stream stop. |
| `hz` | 0.05 to 8 | Rhythm. |
| `ttl` | Pleasure: 1 to 60 seconds. Pain: 0.5 to 2 seconds. | Stream timeout. Defaults to 5 for pleasure and 2 for pain. |
| `tags` | Comma-separated declared names | User overrides. Undeclared names are ignored and warn. |
| `label` | Up to 60 characters | Display text, preserved as sent. |

Out-of-range finite numbers clamp and warn. Malformed or non-finite values
produce `bad_line`.

| Line | Lifecycle |
|---|---|
| Numeric `duration`, without `#key` | One-shot. Pain lasts 0.1 to 5 seconds. Pleasure holds for up to 30 seconds, then releases. |
| `duration=stop` | Stops that stream. Pain stops immediately. Pleasure releases. |
| Other stimulus line | Starts or updates a stream. Numeric duration on an explicit key ends it automatically. |
| `~stop` | Clears this game's stimuli without ending the FAG session. |

Without an explicit key, stream identity is `<kind>.<type>@<location>`,
using `generic` for a missing type and `body` for a missing location.
A stream keeps its original kind and type. A conflicting update warns.
Resend each running stream's full line from the game loop within its `ttl`.
The `@game` heartbeat keeps the feed connected but never refreshes streams.
Five seconds of stimulus-feed silence clears every stimulus.

### Types and regions

| Pain type | Aliases |
|---|---|
| `slash` | `cut`, `bleed` |
| `pierce` | `stab`, `arrow`, `bullet`, `bolt` |
| `blunt` | `punch`, `kick`, `bash` |
| `crush` | `fall` |
| `whip` | `slap`, `spank`, `lash` |
| `bite` | |
| `burn` | `fire` |
| `frost` | `ice`, `cold` |
| `shock` | `electric`, `lightning` |
| `poison` | `acid`, `chemical` |
| `explosion` | `blast` |

| Pleasure type | Aliases |
|---|---|
| `touch` | `caress`, `kiss` |
| `stroke` | `rub`, `handjob` |
| `thrust` | `sex`, `fuck`, `penetrate` |
| `vibrate` | `buzz` |
| `lick` | |
| `suck` | `oral`, `blowjob` |
| `grind` | `ride` |

A type from the other kind uses the requested kind's generic recipe and
warns. For example, `~pleasure.whip` uses generic pleasure.

| Region | Parent | Aliases |
|---|---|---|
| `body` | | Unspecified hit |
| `head` | | `face` |
| `mouth` | `head` | `lips` |
| `neck` | | `throat` |
| `chest` | | `torso`, `breasts`, `pecs` |
| `nipples` | `chest` | |
| `belly` | | `stomach`, `abdomen` |
| `back` | | |
| `arms` | | `arm` |
| `hands` | `arms` | `hand` |
| `groin` | | `crotch`, `pelvis` |
| `genitals` | `groin` | `cock`, `penis`, `balls`, `pussy`, `vagina`, `vulva`, `clit` |
| `anus` | `groin` | `asshole` |
| `butt` | | `ass`, `buttocks` |
| `legs` | | `leg`, `thighs` |
| `feet` | `legs` | `foot` |
| `all` | | Every device |

Each device plays the regions its user picked. `body` is a hit with no
location, and plays only where the user included Unspecified hit. `all` plays
on every device whatever regions are picked, and on every contact of an e-stim
device. The user's other route settings and limits still apply to it:

```text
~pain.explosion location=all intensity=80 duration=0.4
```

### Tags and JSON

Declare tags in the heartbeat:
`@tag <name> [play=<as_sent|pain|pleasure|off>] [boost=<0..100>] <label>`.
Up to 16 tags are accepted per game, first seen wins. Defaults apply until
the user changes them on the game's profile. Play as defaults to As sent,
and Boost defaults to off.

Play as applies before Boost. Off drops the stimulus. When tags disagree,
the first listed tag with an override decides the kind. Changing the kind
uses its generic recipe. Boost uses the largest declared override, applies
only to pain one-shots, and cannot bypass a device's route limits.

The JSON form accepts the same fields:

```json
{
	"game": "elden-ring",
	"declare": {"tags": [{"name": "crit", "label": "Critical hits", "boost": 50}]},
	"stims": [
		{"kind": "pain", "type": "slash", "intensity": 62, "duration": 0.3, "tags": ["crit"]},
		{"kind": "pleasure", "type": "thrust", "key": "scene1", "intensity": 83, "hz": 1},
		{"kind": "pleasure", "type": "thrust", "key": "scene1", "duration": "stop"},
		{"stop": true}
	]
}
```

### Limits and browser requests

Each feed accepts 200 stimulus lines per second and 32 streams.
Stream stops and `~stop` always bypass stimulus rate limits.
Warnings appear in the connect dialog with their code and source line.
The existing 4 KB payload limit still applies to every transport.

WebSocket and POST requests carrying an `Origin` header cannot send
stimuli or tags. They produce `from_web_page` with the origin. Their
variables and events still work in Visual mode, but they never refresh
stimulus freshness. Native mods and shell examples do not send `Origin`.
UDP is unaffected. HTTP and WebSocket requests require `Host` to be
`127.0.0.1` or `localhost` on port 42425.

## Snippets

Each is about ten lines with the heartbeat built in. `send` one line per
change, `fire` for events; both lead with the hello.

### C# (BepInEx)

```csharp
using System.Net.Sockets;
using System.Text;

var udp = new UdpClient();
var ep = new System.Net.IPEndPoint(System.Net.IPAddress.Parse("127.0.0.1"), 42425);
void Send(string lines) =>
    udp.Send(Encoding.UTF8.GetBytes($"@game elden-ring\n{lines}"), ep);

// heartbeat, on a timer or a slow game tick
Send("@var hp 0 1000\n@event death");
// on change and on fire
Send($"hp={player.Health}");
Send("!death");
Send("~pain.slash location=groin intensity=62 duration=0.3");
```

### Java (Fabric, Minecraft)

```java
DatagramSocket sock = new DatagramSocket();
InetAddress loopback = InetAddress.getByName("127.0.0.1");

void send(String lines) throws IOException {
    byte[] bytes = ("@game minecraft\n" + lines).getBytes(StandardCharsets.UTF_8);
    sock.send(new DatagramPacket(bytes, bytes.length, loopback, 42425));
}

// every 2 s from a client tick counter
send("@var hp 0 20\n@event death");
send("hp=" + player.getHealth());          // on change
send("!death");                             // on fire
send("~pain.slash location=groin intensity=62 duration=0.3");
```

### Lua (REFramework)

```lua
local udp = socket.udp()
local function send(lines)
    udp:sendto("@game elden-ring\n" .. lines, "127.0.0.1", 42425)
end

-- heartbeat on a 2 s timer
send("@var hp 0 1000\n@event death")
send("hp=" .. player.hp)   -- on change
send("!death")             -- on fire
send("~pain.slash location=groin intensity=62 duration=0.3")
```

### JavaScript (browser userscript, over WebSocket)

```js
const ws = new WebSocket("ws://127.0.0.1:42425");
const send = (lines) => ws.readyState === 1 && ws.send(`@game elden-ring\n${lines}`);

ws.onopen = () => send("@var hp 0 1000\n@event death"); // hello on connect
setInterval(() => send("@var hp 0 1000\n@event death"), 2000); // heartbeat
send(`hp=${player.hp}`);   // on change
send("!death");            // on fire
```

Browser userscripts send variables and events only. The Origin rule above
refuses their stimuli and tag declarations.

### Python

```python
import socket, threading, time

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
def send(lines):
    sock.sendto(f"@game elden-ring\n{lines}".encode(), ("127.0.0.1", 42425))

def heartbeat():
    while True:
        send("@var hp 0 1000\n@event death")
        time.sleep(2)
threading.Thread(target=heartbeat, daemon=True).start()

send("hp=420")    # on change
send("!death")    # on fire
send("~pain.slash location=groin intensity=62 duration=0.3")
```

### GDScript (Godot)

```gdscript
var udp := PacketPeerUDP.new()
var heartbeat := 0.0

func send(lines: String) -> void:
    udp.set_dest_address("127.0.0.1", 42425)
    udp.put_packet(("@game my-game\n" + lines).to_utf8_buffer())

func _process(delta: float) -> void:
    heartbeat += delta
    if heartbeat >= 2.0:
        heartbeat = 0.0
        send("@var hp 0 1000\n@event death")
    # on change: send("hp=%d" % player.hp)
    # on fire:   send("!death")
    # on a hit:  send("~pain.slash location=groin intensity=62 duration=0.3")
```

## Packaging

A mod package is a zip named `.anymod` with a `mod.json` manifest at the root
plus the mod's files. The manifest mirrors the protocol declarations, so you
write the list once and ship it in both the package and the hello:

```json
{
  "schema": 1,
  "name": "Elden Ring Vitals",
  "game": "elden-ring",
  "version": "1.2.0",
  "author": "someone",
  "framework": "bepinex",
  "variables": [{ "name": "hp", "min": 0, "max": 1000, "note": "Player health" }],
  "events": [{ "name": "death", "note": "Player died" }],
  "stimuli": true,
  "tags": [{ "name": "crit", "label": "Critical hits", "boost": 50 }],
  "files": [{ "path": "FagEldenVitals.dll", "to": "BepInEx/plugins" }],
  "find": { "steam": 1245620, "exe": "Game/eldenring.exe" },
  "requires": [{ "name": "BepInEx", "url": "https://github.com/BepInEx/BepInEx", "files": [{ "path": "BepInEx/core/BepInEx.dll" }] }],
  "links": [{ "kind": "nexus", "url": "https://..." }]
}
```

`links[].kind` is one of `marketplace`, `workshop`, `moddb`, `modrinth`,
`curseforge`, `nexus`, `other`.

With `files`, the app can install the mod: each file is copied into `to`
under the game folder, and Uninstall takes it out again. `find` tells the
installer where the game is (`steam`, `gog` or `epic` ids, optional) and
which executable marks its folder. `requires` lists what must be installed
first, each with the file that proves it, optionally per `gameVersion` (the
executable's file version, such as `1.7.104`). `conflicts` takes the same
`name` and `path` for mods that must not run beside yours. All three are
optional.

```sh
cd my-mod && zip -r EldenRingVitals.anymod mod.json FagEldenVitals.dll
```

Players and creators import the `.anymod` straight into the app. Creators get every variable and event with its declared range
before the game ever runs; publish a profile with Mod zones and the
marketplace asks for the mod's name and at least one source (an uploaded
`.anymod`, external links, or both).

## Signal profiles

Use a variable for a reading that remains meaningful between frames and an
event for a change that happens once. The [GTA VI mod](../mods/gta-vi/README.md)
sends the current wanted level as `wanted` and a rise as `!wanted_up`.
Profiles map these signals or screen zones to labelled controls. Earlier
rows have higher priority. An override fades back to the current result of
the rows below it. The profile stores the mix, levels, timing and guards.
Play saves each person's device and motor choices separately.

## Reference mods

- [Skyrim SE](../mods/skyrim-se)
- [Cyberpunk 2077](../mods/cyberpunk-2077)
- [GTA VI](../mods/gta-vi)
- [Deadlock](../mods/deadlock)

## Notes

- A variable changing is an event too: zones read `goes_up`, `goes_down` and
  `changes` next to `value` and `level`.
- Feeds are matched to the active game by slug. A feed for any other game is
  dropped and flagged in the connect dialog.
- No auth: anything local may send. Values only steer the profile the player
  chose, inside their modulation limits.
- The listener parses numbers and names, nothing else. There is no reply
  channel.

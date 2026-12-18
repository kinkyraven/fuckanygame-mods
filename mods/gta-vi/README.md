# fuckanygame-GTAVIBootleg

For GTA VI single player build 1.0.2.1 on Windows x64, VODKA and
[VISE 0.6.2](https://github.com/letilav0/VISE/releases/tag/v0.6.2).
Use a Fuck Any Game build with **Routes** and **Assign toys** support.

VODKA loads `mods/fuckanygame-GTAVIBootleg.dll`. The adapter in
`plugins/fuckanygame-GTAVIBootleg.asi` connects the DLL to VISE's game
callbacks. One sender publishes game data to `127.0.0.1:42425` over UDP.
The profiles define all device responses, priorities and cooldowns.

## Install

1. Install the VISE runtime beside `vodka.exe`. The installer checks for
   `vise_core.dll` and `xinput1_4.dll`. Close the game before changing mods.
2. [Build the mod](#build-and-test). In Fuck Any Game, import
   `mods/gta-vi/dist/fuckanygame-GTAVIBootleg.anymod`. Choose the folder
   containing `vodka.exe` as the install folder, normally
   `%LOCALAPPDATA%\VODKA`. Enable native mods and both files in VODKA's
   **Mods** section. Disable any earlier GTA VI Vitals sender and adapter.
3. Import templates from `mods/gta-vi/dist/profiles/*.anygame`, or close
   Fuck Any Game and install editable copies from PowerShell. The script
   skips existing profile folders.

   ```powershell
   python -B mods/gta-vi/profiles/profiles.py --install "$env:APPDATA\com.fuckanygame.desktop"
   ```

The optional **Enable optional effects.cmd** helper runs `profiles.py --bind`
with Fuck Any Game closed. It enables matching electrical categories across
unchanged local templates only when exactly one device of that kind is saved.
It preserves existing picks, explicit clears and device limits. Review each
assignment at Play.

After loading a character, check `vise.log` beside `vodka.exe` for
`fuckanygame-GTAVIBootleg receiving player data`. To uninstall, close the game
and remove the mod through Fuck Any Game, or remove both files listed above.
VISE is a separate dependency.

## Build and test

With Visual Studio 2022 C++ tools, Rust (MSVC), CMake 3.24+ and Python 3.11+, run
`python -B mods/gta-vi/package.py` from the repository root. This downloads
the pinned SDK, checks its SHA-256 and tests the build. The isolated UDP
test skips if port 52425 is busy.

## Play

1. Launch GTA VI through VODKA. In Fuck Any Game, open **Grand Theft Auto VI**
   and choose **OSSM Health**, **OSSM Wanted** or a variant. Keep **Visual**
   mode selected. These templates work with a hidden HUD.
2. Select **Play**. These templates only read the mod feed, so you can skip
   screen capture. Under **Assign toys**, review the saved choices for each control. The app
   suggests compatible motors for controls you haven't assigned. You can
   choose several toys for one control or pick individual motors on one toy.
3. Check device limits and enabled routes before choosing **Start**. Start
   saves assignments separately from the shared profile. An unassigned
   control sends nothing.

OpenShock and Beautiful Estim categories start off and receive no automatic
suggestions. To use either, enable its category in the profile editor, then
assign a device at Play. For a read-only download, select **Edit copy** first.
OpenShock also requires an enabled Pain route. The OSSM Bluetooth driver
currently exposes speed. Stroke requires a device with a position control.

## Edit a profile

**Add signal** lists unused mod signals and screen zone readings. Select a
cell to edit the response for one control. **Override**, **Add** and
**Subtract** combine responses in priority order. Drag the most important
row to the top. For example, **Wanted stars** tracks the current count while
**Star gained** fires once when the count increases, even on a multi-star jump.

The eight templates combine two speed profiles with optional OpenShock and
Beautiful Estim categories, individually or together.

* **Health** requests 10%, 55% and 100% speed at full, half and zero health.
  Each damage event sets speed to 100% for 500 ms. Death holds it at 100%
  while the player is active and dead. Respawn clears pending boosts.
* **Wanted** adds a three-second fade from 100% back to the current health
  speed each time the star count increases.
* **OpenShock** requests a 300 ms pulse at 10% on damage, with a two-second
  cooldown in the profile. Device limits and transport delays affect output.
* **Beautiful Estim** uses the Pleasure control. Its level follows missing
  health and stars, changes briefly on damage, healing, star gains and
  respawn, and mutes during death.

## Signals

| Source | Current values | Events |
| --- | --- | --- |
| Player | `active`, `health`, `dead`, `armour` | `damage`, `armour_hit`, `healed`, `death`, `wasted`, `respawn` |
| Wanted | `wanted`, `being_arrested` | `wanted_up`, `wanted_down`, `wanted_cleared`, `busted` |
| Crime | `crime_active`, `witnesses_active`, `police_incident` | `crime_committed`, `crime_witnessed`, `cops_called`, `crime_reported` |
| Action | `shooting`, `on_fire`, `camera_shake` | `shooting_started`, `shooting_stopped` |
| Movement | `sprinting`, `jumping`, `falling`, `ragdoll`, `swimming`, `underwater` | `jump`, `ragdoll_started` |
| Controller | `rumble_ready`, `rumble`, `rumble_heavy`, `rumble_light` | `rumble_started`, `rumble_stopped` |
| Travel | `speed_kmh`, `in_vehicle`, `vehicle_health`, `engine_health` | `vehicle_enter`, `vehicle_exit`, `vehicle_damage` |
| World | `time_minutes`, `night`, `waypoint`, `radio` | |

Health values are percentages. Time is measured in minutes since midnight.
An armour drop also fires `damage`. The app accepts at most one event per
name every 100 ms. The first sample after an interruption establishes a
baseline without firing hit or star events.

`busted` marks the start of an arrest. Escaping a pursuit alone won't trigger
it. `wasted` and `death` fire together, so use one of them per response.
`shooting` follows the game's player state. The start and stop events mark
changes in that state. A continuous burst can count as one action.

### Crime signals

Add each event separately under **Add signal**. They can occur in the same
frame, independently of wanted stars.

* `crime_committed` fires when the game first registers a crime against the
  player. Further offences can share the same record while `crime_active` is on.
* `crime_witnessed` fires when the first witness becomes active for the
  player. `witnesses_active` stays on while the game tracks any witnesses.
* `cops_called` is experimental. It checks for a new
  [witness call](https://github.com/ragetools/vi-natives/blob/main/game-events/EVENT_SHOCKING_WITNESS_CALL_FOR_LAW.md)
  within 60 metres while the player has a witness or on the frame that witness
  clears. The game does not identify the caller in this check. A nearby
  unrelated call can qualify, and distant calls can be missed.
* `crime_reported` uses a new player police incident as a proxy for a report.
  Police can open an incident directly. Reports merged into the same incident
  won't fire again. `police_incident` stays on until the incident clears.

### Controller feedback

On Windows with ViGEmBus installed, the mod opens a temporary Xbox controller
to receive vibration. It sends no button or stick input. `rumble_ready` indicates
that the receiver opened. VODKA must direct feedback to that controller.
If it selects a physical pad exclusively, the receiver can stay silent. With
no driver, the other game signals still work.

The two motor readings are percentages. `rumble` takes the larger of them.
Short peaks are held for one sample. After 350 ms without feedback the
readings return to zero. This captures controller motor requests and excludes
DualSense audio haptics and adaptive trigger effects.

The sender publishes changes immediately and repeats current values every
100 ms. A missing player or failed required read clears `active`. A watchdog
checks every 50 ms and clears it after 350 ms without new frames. The sender
repeats the inactive packet twice. The templates require `active` for output.
If the game crashes or all three packets are lost, the app expires a silent
feed after five seconds.

## Licence

[MIT](LICENSE) · [Rumble dependencies](rumble/THIRD-PARTY.txt) · VISE.txt in both archives

# FEG Deadlock

Experimental Windows integration. Valve has not confirmed this use is permitted.
Avoid competitive play. The VPK changes a HUD layout, so ban risk remains.

## Install

1. Extract `feg-deadlock.zip` outside the game directory. Disable any previous event add-on and close its companion.
2. Import `feg-deadlock.vpk` as a [local mod](https://docs.deadlockmods.app/using-mod-manager/library) and enable it. Other add-ons that replace `hud_data_feed.vxml_c` conflict.
3. Add `-condebug` to Deadlock's Steam launch options. This writes a local console log that can grow over time.
4. Restart Fuck Any Game and import `feg-deadlock.anymod`. It declares the five events for the profile editor. Run `feg-deadlock.exe`, then start Deadlock.
5. Check the Deadlock profile's Mod Link signals with devices disconnected first. Close the companion or press Ctrl+C to stop forwarding.

Events are `death`, `kill`, `assist`, `ability_used` and `cooldown_ready`. Abilities combine all signature slots. These are HUD observations and can miss events, particularly when panels change or the player is spectating.

The companion finds Steam libraries automatically. For a custom path, pass the full path to `game\citadel\console.log` as its first argument. Deadlock profiles disable gameplay hooks and the overlay chip in the updated app. The OS panic shortcut remains available.

## How it works

The FEG Panorama script reads local HUD transitions and logs `[FEG-DL/1] <session_ms> <sequence> <time_ms> <event>`. It emits a heartbeat every two seconds. The companion skips history, accepts only fresh, ordered FEG records and sends fixed signals to `127.0.0.1:42425`. Mod Link expires after five seconds of silence. All device mappings stay in the app.

## Build and test

Run `python mods/deadlock/package.py` on Windows with Rust, cargo-about and Node installed. The build downloads a checksum-pinned [Modlock compiler](https://paralin.github.io/modlock/reference/cli), packages the VPK and checks its compiled script against a simulated HUD. Outputs go to `dist`. Recheck the [HUD layout](https://github.com/SteamTracking/GameTracking-Deadlock/tree/master/game/citadel/pak01_dir/panorama/layout) after game updates.

## Licence

[MIT](LICENSE) · Dependency notices are in `THIRD-PARTY.txt` in the ZIP.

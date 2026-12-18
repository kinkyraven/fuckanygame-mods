# Deadlock

**Experimental.** Tracks kills, assists, deaths, abilities and cooldowns. HUD updates can cause missed events.

1. [Build the ZIP](#build) and unzip it outside the game folder. Close older companions.
2. Enable `feg-deadlock.vpk` as a [local mod](https://docs.deadlockmods.app/using-mod-manager/library). Disable other add-ons that replace `hud_data_feed.vxml_c`.
3. Add `-condebug` to Deadlock's Steam launch options. This creates a log that grows over time.
4. Restart Fuck Any Game. Import `feg-deadlock.anymod` under **Library → Import**.
5. Run `feg-deadlock.exe`, then open Deadlock. Test **Game mod → Connect** with devices disconnected. Press **Ctrl+C** to stop the companion.

## Build

On Windows with Rust, cargo-about, Node.js and Python, run `python mods/deadlock/package.py`.

[MIT](LICENSE). The ZIP in `mods/deadlock/dist` includes third-party notices.

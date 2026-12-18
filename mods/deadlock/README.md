# Deadlock

**Experimental.** A HUD add-on logs kills, assists, deaths, ability use and cooldowns. The companion reads the log. HUD changes can cause missed events.

[Build from source](#build)

## Install

1. Extract `feg-deadlock.zip` outside the game folder. Disable earlier event add-ons and close their companions.
2. Enable `feg-deadlock.vpk` as a [local mod](https://docs.deadlockmods.app/using-mod-manager/library). Disable other add-ons replacing `hud_data_feed.vxml_c`.
3. Add `-condebug` to Steam launch options. The console log can grow over time.
4. Restart Fuck Any Game. Import `feg-deadlock.anymod` via **Library → Import**.
5. Run `feg-deadlock.exe`, then start Deadlock. Check **Game mod → Connect** with devices disconnected. Press Ctrl+C in the companion to stop.

## Build

Windows · Rust · cargo-about · Node.js · Python

```powershell
python mods/deadlock/package.py
```

**Output** · `mods/deadlock/dist/feg-deadlock.zip`

[MIT](LICENSE) · Third-party notices in the ZIP

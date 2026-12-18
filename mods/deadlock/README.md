# Deadlock companion

Experimental. Valve has not confirmed this use is permitted. Avoid competitive play.
The [Lovelock add-on](https://gamebanana.com/mods/710227) changes Deadlock's HUD scripts.
The companion only reads the resulting console log. It never installs game files.

## Install

1. Install the Lovelock Panorama add-on separately. Leave Lovelock's device companion closed.
2. Add `-condebug` to Deadlock's Steam launch options. This writes a local log that can grow over time.
3. [Build the companion](#build-and-test). Restart Fuck Any Game. Import `feg-deadlock.anymod` to make the events available while editing. It contains declarations only.
4. Run `feg-deadlock.exe` outside the game directory, then start Deadlock. Steam libraries are detected automatically. For a custom path, pass the full path to `game\citadel\console.log` as the first argument.
5. Use a Deadlock profile with Mod Link event inputs. Check the signals with devices disconnected first. Close the companion or press Ctrl+C to stop forwarding.

The five events are `death`, `kill`, `assist`, `ability_used` and `cooldown_ready`. The last two combine all slots. The app controls the device mappings. The feed appears on the first fresh Lovelock record and times out after about 35 seconds of silence. The next record reconnects it.

Deadlock playback disables the app's key listener and overlay chip. If another session already started the listener, fully exit and reopen Fuck Any Game before starting the game. The OS panic shortcut remains available.

## Build and test

Run `python mods/deadlock/package.py` on Windows with Rust and cargo-about installed.
The ZIP in `dist` excludes the third-party add-on. The reader targets [Lovelock schema 1](https://github.com/a55uka/aaahgock/blob/fd49220dccde1056e27b7df0f97ec90cdad2e808/mod/panorama/scripts/death_http_bridge.js). Verify the log prefix and event timing again after game or add-on updates.

## Licence

[MIT](LICENSE) · `THIRD-PARTY.txt` in `dist/feg-deadlock.zip`

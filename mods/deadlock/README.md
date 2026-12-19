# Deadlock

The Windows companion reads events from the HUD add-on's log. If you have the ZIP, [skip the build](#how-to-run).

## How to build

Install Rust, Node.js and Python 3. Run `cargo install cargo-about`, then `python package.py` in this folder to create `dist/feg-deadlock.zip`.

## How to run

1. Extract the ZIP outside the game folder. Enable `feg-deadlock.vpk` as a [local mod](https://docs.deadlockmods.app/using-mod-manager/library). Disable other add-ons that replace `hud_data_feed.vxml_c`.
2. Add `-condebug` to Deadlock's Steam launch options.
3. Restart Fuck Any Game. Use **Library → Import** to open `feg-deadlock.anymod`.
4. Choose **Library → New**, select Deadlock, then choose **Game mod**.
5. Run `feg-deadlock.exe` from the ZIP or `companion.exe` under **Show files**. Launch Deadlock and use an ability in a match. Check **Signals** for a recent `ability_used` event.

If Steam detection fails, run `.\feg-deadlock.exe "C:\path\to\Deadlock\game\citadel\console.log"`. Press **Ctrl+C** to stop the companion. Remove `-condebug` to stop logging.

*AI assisted.*

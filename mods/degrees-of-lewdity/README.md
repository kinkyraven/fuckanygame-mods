# Degrees of Lewdity

The Windows companion opens your own copy of the game in a window and sends what happens to Fuck Any Game. It never changes the game files.

## How to build

Install Rust, Node.js and Python 3. Run `cargo install cargo-about`, then `python package.py` in this folder to create `dist/feg-degrees-of-lewdity.anymod`.

## How to run

1. Download [the game](https://www.vrelnir.com/) and extract it.
2. Use **Library → Import** to open `feg-degrees-of-lewdity.anymod`.
3. Choose **Library → New**, select Degrees of Lewdity, then choose **Game mod**.
4. Run `companion.exe` under **Show files** and pick the game's HTML file. It opens the same file next time.
5. Start an encounter and check **Signals** for `scene`.

To switch versions, drop another HTML file on `companion.exe`. All versions share saves. Bring saves from your browser with the game's **Save to file** and **Load from file**.

## Signals

| Signal | Value |
| --- | --- |
| `front`, `back`, `mouth` | 30-70 for touch, 60-100 for penetration. Front is penis or vagina. |
| `front_thrust`, `back_thrust` | Penetration only, for machines |
| `scene`, `thrust` | The strongest of the above, for a single toy. `scene` stays at 30 or more during a scene. |
| `arousal`, `nonconsent`, `active` | Player arousal, non-consensual scene, game open |

Levels follow your partner's arousal and reach 100 at orgasm. After two minutes without a click, everything except `active` drops to 0.

*AI assisted.*

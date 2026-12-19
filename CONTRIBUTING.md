# Contribute a mod

[Start with the mod guide](docs/mod-development.md#mod-an-existing-game). Keep your README short. List prerequisites, the build command, what to install and one action that proves the mod works.

## Prepare a release

1. Add `mods/<slug>/mod.json` with a stable `game` slug, a display name in `gameName` and a numeric `version` such as `1.0.0`. Use `"draft": true` or `"version": "dev"` until tested.
2. Signals alone need no build script. For plugins or companions, put `package.py` or `package.ps1` beside the manifest. Write one `.anymod` to `dist/` with the original manifest, licences, notices, `DETAILS.md` if present and any manual setup files. Put tests in `test.py`, `test.ps1` or the build itself. Fail the command on errors.
3. From the repo root, run `python ci/release.py build --folder <slug>`. For a [variant](docs/mod-development.md#operating-systems-and-game-builds), use its full folder, such as `<slug>/windows/shared`. [Test the package](#test-the-package) in `target/artifact/`.

PRs test affected targets, including drafts. Changes to shipped inputs, including shared code, require a higher version. Never reuse a release by moving it to a new target.

Once publishing is enabled, an approved merge publishes new releases to the signed catalogue. The desktop checks at startup and hourly. Players choose when to import or install. [Companion startup](docs/mod-development.md#windows-companions) requires separate approval.

## Test the package

1. Install the packaged files by following your README.
2. With playback stopped, open **Library → New**, choose the game and select **Game mod**.
3. Trigger each action in the game. Check **Signals** for the expected values and events. Check that pausing or exiting clears stale values.
4. In your pull request, list the OS, game and dependency versions you tested. Describe what you checked in game.

**Submitting a broken mod will get you banned from this repository.**

## AI assistance

Mark the mod **AI assisted** in its README. In the pull request, name the model, describe the review process and list any other models that reviewed the code. Mention whether the author has shipped other working projects on GitHub.

import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from zipfile import ZipFile

import release
from mod_plan import releases


def manifest(game, **fields):
    return json.dumps({"schema": 1, "game": game, "name": "Signals", "version": "1.0.0",
                       "events": [{"name": "hit"}], **fields}).encode()


class Packages(unittest.TestCase):
    @patch.dict(os.environ, MOD_CATALOG_PUBLIC_KEY="test-only")
    def test_only_a_missing_catalog_bootstraps_a_release(self):
        with patch("release.urlopen", side_effect=HTTPError(release.CATALOG, 404, "Missing", {}, None)) as fetch:
            self.assertEqual(release.published(), {})
            self.assertEqual(fetch.call_args.args[0].get_header("User-agent"), "FuckAnyGame/ModCatalog")
        with patch("release.urlopen", side_effect=HTTPError(release.CATALOG, 403, "Forbidden", {}, None)):
            with self.assertRaises(HTTPError):
                release.published()

    def test_reconciliation_recovers_missed_pushes_and_skips_only_known_bytes(self):
        files = {"mods/one/mod.json": manifest("one"), "mods/one/code.cpp": b'#include "fag_stim.hpp"',
                 "sdk/cpp/sdk.h": b"sdk"}
        previous = {"one": next(releases(files, {}))["record"]}
        files.update({"mods/two/mod.json": manifest("two"), "mods/three/mod.json": manifest("three"),
                      "mods/work/mod.json": manifest("work", version="dev"),
                      "mods/preview/mod.json": manifest("preview", draft=True),
                      "mods/skyrim-se/mod.json": manifest("the-elder-scrolls-v-skyrim-special-edition",
                                                          name="SexMods for Skyrim", version="0.1.1", target={"os": "windows"}),
                      "mods/cyberpunk-2077/mod.json": manifest("cyberpunk-2077", name="SexMods for Cyberpunk 2077", version="0.1.1")})
        self.assertEqual(len(release.matrix(files, previous, True)["include"]), 6)
        self.assertEqual([job["folder"] for job in release.matrix(files, previous, False)["include"]], ["three", "two"])
        for name in ("mods/one/code.cpp", "sdk/cpp/sdk.h"):
            with self.assertRaisesRegex(ValueError, "newer version"):
                list(releases({**files, name: b"changed"}, previous))
        for version in ["0.9.9", "1.0.00", "1.0", "beta"]:
            with self.assertRaises(ValueError):
                list(releases({**files, "mods/one/mod.json": manifest("one", version=version)}, previous))

    def test_pr_scope_and_runner_cost(self):
        files = {"mods/one/mod.json": manifest("one"), "mods/one/CMakeLists.txt": b"../../sdk/cpp",
                 "mods/one/package.ps1": b"build", "mods/next/mod.json": manifest("next", draft=True),
                 "mods/next/package.py": b"../../about.toml", "mods/signals/mod.json": manifest("signals"),
                 "mods/fps/windows/shared/mod.json": manifest("fps", target={"os": "windows"}),
                 "mods/fps/linux/shared/mod.json": manifest("fps", target={"os": "linux"})}

        def jobs(*paths):
            return {j["folder"]: j["runner"] for j in release.matrix(files, {}, True, paths)["include"]}

        self.assertFalse(jobs("docs/guide.md", "CONTRIBUTING.md", "ci/test_release.py", "sdk/other/README.md"))
        self.assertEqual(jobs("mods/signals/mod.json"), {"signals": "ubuntu-24.04"})
        self.assertEqual(jobs("mods/one/deleted.cpp"), {"one": "windows-2022"})
        self.assertEqual(jobs("sdk/cpp/fag_stim.hpp"), {"one": "windows-2022"})
        self.assertEqual(jobs("about.toml"), {"next": "windows-2022"})
        self.assertEqual(jobs("mods/fps/windows/shared/mod.json"), {"fps/windows/shared": "ubuntu-24.04"})
        self.assertEqual(set(jobs("mods/fps/shared.hpp")), {"fps/windows/shared", "fps/linux/shared"})
        previous = {j["folder"]: j["record"] for j in releases(files, {}) if j["state"] == "release"}
        self.assertEqual(release.matrix(files, previous, False), {"include": []})

    def test_targets_are_independent_and_conflicts_fail_closed(self):
        files = {f"mods/fps/{os}/shared/mod.json": manifest("fps", target={"os": os}) for os in ("windows", "linux")}
        previous = {job["folder"]: job["record"] for job in releases(files, {})}
        files["mods/fps/linux/shared/mod.json"] = manifest("fps", target={"os": "linux"}, version="1.0.1")
        self.assertEqual(release.matrix(files, previous, False)["include"],
                         [{"mod": "fps", "folder": "fps/linux/shared", "key": "fps-linux-shared", "runner": "ubuntu-24.04"}])
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            list(releases({**files, "mods/other/mod.json": manifest("fps", target={"os": "linux"})}, {}))
        with self.assertRaisesRegex(ValueError, "Expected"):
            list(releases({"mods/fps/windows/1.0/mod.json": manifest("fps", target={"os": "macos"})}, {}))

    def test_os_sources_are_shared_only_by_their_consumers(self):
        files = {"mods/fps/mod.json": manifest("fps", target={"os": "windows"}),
                 "mods/fps/windows/1/mod.json": manifest("fps", target={"os": "windows", "gameVersions": ["1"]}),
                 "mods/fps/windows/2/mod.json": manifest("fps", target={"os": "windows", "gameVersions": ["2"]}),
                 "mods/fps/linux/shared/mod.json": manifest("fps", target={"os": "linux"})}
        shared = "mods/fps/windows/src/routing.cpp"
        files[shared] = b"original"
        windows = {"fps", "fps/windows/1", "fps/windows/2"}

        def affected(path):
            return {j["folder"] for j in release.matrix(files, {}, True, [path])["include"]}

        self.assertEqual(affected(shared), windows)
        self.assertEqual(affected("mods/fps/mod.json"), {"fps"})
        self.assertEqual(affected("mods/fps/core.cpp"), windows | {"fps/linux/shared"})
        self.assertEqual(affected("mods/fps/windows/1/plugin.cpp"), {"fps/windows/1"})
        self.assertEqual(affected("mods/fps/linux/src/routing.cpp"), {"fps/linux/shared"})
        previous = {job["folder"]: job["record"] for job in releases(files, {})}
        for updated in [{**files, shared: b"edit"}, {p: b for p, b in files.items() if p != shared}]:
            current = {job["folder"]: job["record"] for job in releases(updated, {})}
            self.assertEqual({k for k in previous if previous[k] != current[k]}, windows)
            with self.assertRaisesRegex(ValueError, "newer version"):
                list(releases(updated, previous))
            for folder in windows:
                path = f"mods/{folder}/mod.json"
                updated[path] = updated[path].replace(b"1.0.0", b"1.0.1")
            for pr in (True, False):
                jobs = release.matrix(updated, previous, pr, [shared])["include"]
                self.assertEqual({job["folder"] for job in jobs}, windows)

    def test_reserved_desktop_entries_cannot_invalidate_the_catalog(self):
        for game, name in [("training-dummy", "Signals"), ("counter-strike-2", "Game State Integration"),
                           ("dota-2", "Game State Integration"), ("demo", "Invalid\nname")]:
            with self.subTest(game=game), self.assertRaises(ValueError):
                list(releases({"mods/example/mod.json": manifest(game, name=name)}, {}))
        self.assertEqual(len(list(releases({"mods/extra/mod.json": manifest("dota-2")}, {}))), 1)
        for game in ("con", "aux", "prn", "nul", "com1", "lpt9"):
            with self.subTest(game=game), self.assertRaises(ValueError):
                list(releases({"mods/example/mod.json": manifest(game)}, {}))
        self.assertEqual(len(list(releases({"mods/example/mod.json": manifest("con-quest")}, {}))), 1)

    def test_new_releases_of_legacy_packages_must_declare_their_target(self):
        fields = {"name": "SexMods for Cyberpunk 2077", "version": "0.1.2"}
        path = "mods/cyberpunk-2077/mod.json"
        with self.assertRaisesRegex(ValueError, "declare the target"):
            list(releases({path: manifest("cyberpunk-2077", **fields)}, {}))
        doc = manifest("cyberpunk-2077", target={"os": "windows"}, **fields)
        self.assertEqual(next(releases({path: doc}, {}))["state"], "release")

    def test_invalid_signals_fail_before_building_or_blocking_publication(self):
        def plan(**fields):
            files = {"mods/demo/mod.json": manifest("demo", **fields)}
            return release.matrix(files, {}, True)["include"]

        for fields in ({"events": [{"name": "player-hit"}]}, {"events": [{"name": "hit"}, {"name": "Hit"}]},
                       {"events": [{"name": f"hit{i}"} for i in range(65)]}, {"events": ["hit"]},
                       {"variables": [{"name": "hp", "min": 100, "max": 0}]},
                       {"variables": [{"name": "hp", "min": False, "max": 1}]}):
            with self.subTest(fields=fields), self.assertRaises(ValueError):
                plan(**fields)
        self.assertEqual(len(plan(events=[{"name": "hit"}], variables=[{"name": "Hit", "max": 5}])), 1)
        self.assertEqual(len(plan(events=[], stimuli=True)), 1)

    def test_no_script_signal_package_and_receipt(self):
        with TemporaryDirectory() as tmp, patch.object(release, "ROOT", Path(tmp)):
            folder = Path(tmp, "mods/new-game")
            folder.mkdir(parents=True)
            files = {"mod.json": manifest("new-game"), "LICENSE": b"licence", "README.md": b"usage",
                     "DETAILS.md": b"details", "THIRD-PARTY-NOTICES.txt": b"notices"}
            for name, data in files.items():
                (folder / name).write_bytes(data)
            staged = Path(tmp, "out")
            release.build(folder, "a" * 40, staged)
            self.assertEqual(release.checked_archive(staged / "mod.anymod"), files)
            self.assertEqual(json.loads((staged / "release.json").read_text())["folder"], "new-game")

    def test_companion_executable_stays_out_of_game_files_and_requires_windows(self):
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)
            package = folder / "mod.anymod"
            for fields in ({}, {"target": {"os": "linux"}},
                           {"target": {"os": "windows"}, "files": [{"path": "companion.exe", "to": "Mods"}],
                            "find": {"exe": "game.exe"}}):
                doc = manifest("demo", framework="Windows companion", **fields)
                (folder / "mod.json").write_bytes(doc)
                with ZipFile(package, "w") as output:
                    output.writestr("mod.json", doc)
                    for name in ("companion.exe", "README.md", "LICENSE"):
                        output.writestr(name, b"fixture")
                with self.subTest(fields=fields), self.assertRaisesRegex(ValueError, "companion target"):
                    release.verify_package(folder, package)

    def test_companion_hud_and_plugin_parity(self):
        with TemporaryDirectory() as tmp:
            folder = Path(tmp, "deadlock")
            folder.mkdir()
            doc = manifest("deadlock", target={"os": "windows"})
            (folder / "mod.json").write_bytes(doc)
            archive = folder / "signals.anymod"
            with ZipFile(archive, "w") as package:
                package.writestr("mod.json", doc)
                package.writestr("companion.exe", b"exe")
            with self.assertRaisesRegex(ValueError, "Incomplete"):
                release.verify_package(folder, archive)
            with ZipFile(archive, "a") as package:
                for name in ("feg-deadlock.vpk", "README.md", "LICENSE", "THIRD-PARTY.txt"):
                    package.writestr(name, b"extra")
            release.verify_package(folder, archive)
            folder = Path(tmp)
            doc = manifest("game", files=[{"path": "x.dll", "to": "Data"}])
            (folder / "mod.json").write_bytes(doc)
            with ZipFile(archive, "w") as package:
                package.writestr("mod.json", doc)
                package.writestr("x.dll", b"one")
            manual = folder / "manual.zip"
            with ZipFile(manual, "w") as package:
                package.writestr("Data/x.dll", b"two")
            with self.assertRaisesRegex(ValueError, "inconsistent"):
                release.verify_package(folder, archive, manual)


if __name__ == "__main__":
    unittest.main()

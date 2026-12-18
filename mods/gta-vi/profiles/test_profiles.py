import json
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import profiles


HERE = Path(__file__).resolve().parent


class Profiles(unittest.TestCase):
    def setUp(self):
        self.data = Path(self.enterContext(TemporaryDirectory(dir=HERE)))
        self.combined = self.data / "profiles/gta-vi-wanted-openshock-estim"
        self.enterContext(redirect_stdout(StringIO()))

    def test_portable_profiles_match_raw_signals_and_keep_devices_local(self):
        manifest = json.loads((HERE.parent / "mod.json").read_bytes())
        variables = {v["name"]: (v["min"], v["max"]) for v in manifest["variables"]}
        events = {e["name"] for e in manifest["events"]}
        profiles.bundles(self.data)
        packages = list(self.data.glob("*.anygame"))
        self.assertEqual(len(packages), 8)
        for package in packages:
            with ZipFile(package) as archive:
                self.assertEqual(archive.namelist(), ["profile.json"])
                profile = json.loads(archive.read("profile.json"))
            self.assertEqual(profile["game"]["slug"], manifest["game"])
            self.assertEqual(profile["mod"]["name"], manifest["name"])
            for zone in profile["zones"]:
                config = zone["config"]
                if "range" in config:
                    self.assertEqual(variables[config["name"]], (config["range"]["min"], config["range"]["max"]))
                else:
                    self.assertIn(config["name"], events)
            routing = profile["routing"]
            self.assertEqual([c["id"] for c in routing["categories"] if c["enabled"]], ["ossm"])
            self.assertNotIn("driveToys", profile)
            speed = {r["source"]["zone"]: c["response"] for r in routing["rows"]
                     for c in r["cells"] if c["channel"] == "speed"}
            self.assertEqual(speed["health"], profiles.track(100, 100, 10))
            self.assertEqual(speed["damage"], profiles.pulse(100, hold=500))
            self.assertEqual("wanted_up" in speed, "wanted" in package.stem)
            if "wanted_up" in speed:
                self.assertEqual(speed["wanted_up"]["fadeMs"], 3000)
            self.assertEqual(routing["resetOn"], profiles.source("respawn"))
            self.assertEqual(routing["requires"], profiles.source("active"))

    def test_missing_or_ambiguous_devices_stay_off_and_existing_picks_survive(self):
        profiles.install(self.data)
        local = self.combined / "local.json"
        profile = self.combined / "profile.json"
        profiles.bind(self.data)
        self.assertNotIn("driveToys", json.loads(local.read_bytes()))
        devices = self.data / "devices.json"
        saved = [{"transport": "openShock", "id": "a"}, {"transport": "openShock", "id": "b"},
                 {"transport": "beautifulEstim", "id": "c"}]
        devices.write_bytes(profiles.encode({"schema": 1, "devices": saved}))
        profiles.bind(self.data)
        _, shock, estim = json.loads(profile.read_bytes())["routing"]["categories"]
        self.assertFalse(shock["enabled"])
        self.assertTrue(estim["enabled"])
        self.assertEqual(json.loads(local.read_bytes())["driveToys"], {"category:estim:pleasure:pleasure": ["c"]})
        other = self.data / "profiles/gta-vi-health-openshock/profile.json"
        custom = json.loads(other.read_bytes())
        custom["routing"]["rows"][1]["cells"][1]["response"]["level"] = 5
        other.write_bytes(profiles.encode(custom))
        devices.write_bytes(profiles.encode({"schema": 1, "devices": saved[1:]}))
        profiles.install(self.data)
        profiles.bind(self.data)
        self.assertEqual(json.loads(other.read_bytes()), custom)
        self.assertTrue(all(d["enabled"] for d in json.loads(profile.read_bytes())["routing"]["categories"]))
        self.assertEqual(json.loads(local.read_bytes())["driveToys"], {
            "category:openshock:shock:shock": ["b"], "category:estim:pleasure:pleasure": ["c"],
        })

    def test_explicitly_cleared_and_legacy_picks_are_not_replaced(self):
        profiles.install(self.data)
        local = self.combined / "local.json"
        picks = {"category:openshock:shock:shock": [], "category:estim": ["previous"]}
        local.write_bytes(profiles.encode({**json.loads(local.read_bytes()), "driveToys": picks}))
        devices = [{"transport": transport, "id": role} for role, transport in profiles.TRANSPORTS.items()]
        (self.data / "devices.json").write_bytes(profiles.encode({"schema": 1, "devices": devices}))
        profiles.bind(self.data)
        self.assertEqual(json.loads(local.read_bytes())["driveToys"], picks)
        categories = json.loads((self.combined / "profile.json").read_bytes())["routing"]["categories"]
        self.assertFalse(any(category["enabled"] for category in categories[1:]))


if __name__ == "__main__":
    unittest.main()

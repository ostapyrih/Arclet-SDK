"""game.json -> the signed requirements of an ABI 1.0 package (sdk/tools/compatibility.py)."""
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tools"))
sys.path.insert(0, str(ROOT / "sdk/tests/admission"))
import arclet_compat as ac  # noqa: E402
from compatibility import requirements, resolve  # noqa: E402
import build  # noqa: E402
import ed25519  # noqa: E402

# Public deterministic test seed, never used by a release or installed SDK.
TEST_SEED = bytes(range(32))
SDK = json.loads((ROOT / "sdk.json").read_bytes())["version"]
ABI = (1, 0)


def blob(meta, signed=True):
    data = build.package("compat-test", {"meta": meta}, build.policy())
    if signed:
        data += b"ARSG" + ed25519.public_key(TEST_SEED)[:4] + ed25519.sign(TEST_SEED, data)
    return data


class RequirementsTest(unittest.TestCase):
    def test_buttons_become_actions(self):
        req = requirements({"requires": {"buttons": ["a", "dpad", "x"], "axes": 2}, "uses": {"buttons": ["l1"]}})
        self.assertEqual(req["requires"]["actions"], ["confirm", "move"])
        self.assertEqual(req["requires"]["buttons"], ["x"])
        self.assertEqual(req["uses"]["buttons"], ["x", "l1"])
        self.assertEqual(req["requires"]["axes"], 2)
        # The default is the core set: every console can move, confirm and go back.
        self.assertEqual(requirements({})["requires"]["actions"], ["confirm", "back", "move"])

    def test_features_become_interfaces_permissions_and_hardware(self):
        req = requirements({"requires": {"features": ["3d", "cloud-files"]}, "uses": {"features": ["net", "sd"]},
                            "net": {"hosts": ["example.org"]}})
        self.assertEqual(req["interfaces"]["r3d"], ((1, 0), True))
        self.assertEqual(req["interfaces"]["files"], ((1, 0), True))
        self.assertEqual(req["interfaces"]["net"], ((1, 0), False))
        self.assertEqual(req["permissions"], ["cloud-files", "net"])
        self.assertEqual(req["uses"]["hardware"], ["sd"])
        self.assertEqual(req["requires"]["hardware"], [])
        for name in ("core", "display", "gfx", "input", "saves"):
            self.assertEqual(req["interfaces"][name], ((1, 0), True))
        self.assertNotIn("local", req["interfaces"])

    def test_display_and_canvas(self):
        self.assertEqual(requirements({})["canvas"], {"min": (128, 64), "formats": ["index4", "index8"]})
        color = requirements({"display": ["color"], "canvas": {"min": [240, 160], "formats": ["index8"]}})
        self.assertEqual((color["panels"], color["canvas"]["min"]), (["color"], (240, 160)))
        arduboy = requirements({"type": "arduboy"})
        self.assertEqual(arduboy["panels"], ["mono"])

    def test_rejected_declarations(self):
        for meta, error in [({"display": []}, "display"), ({"uses": {"axes": True}}, r"uses.axes"),
                            ({"requires": {"features": ["made-up"]}}, r"requires.features"),
                            ({"requires": {"buttons": ["turbo"]}}, "unknown button"),
                            ({"ram": 1024, "ram_wanted": 1}, "ram_wanted"),
                            ({"world": {}}, "Worlds is retired"),
                            ({"net": {"hosts": ["example.org"]}}, '"net" feature'),
                            ({"interfaces": {"r3d": "1.1"}}, "list the feature"),
                            ({"canvas": {"min": [0, 64]}}, "canvas.min")]:
            with self.subTest(meta=meta), self.assertRaisesRegex(ValueError, error):
                requirements(meta)


class FloorTest(unittest.TestCase):
    def test_floor_comes_from_interfaces_not_the_sdk(self):
        sdk, minimum, floor, _ = resolve(ROOT, {"sdk": SDK}, ABI)
        self.assertEqual(ac.text(sdk), SDK)
        self.assertEqual(minimum, floor)
        self.assertEqual(floor, ac.version(json.loads((ROOT / "sdk/compatibility.json").read_bytes())["base"], "base"))
        declared = resolve(ROOT, {"sdk": SDK, "min_system": "9.0.0"}, ABI)
        self.assertEqual(declared[1:3], ((9, 0, 0), floor))

    def test_actionable_errors(self):
        for meta, abi, error in [({"sdk": "0.0.1"}, ABI, "exact SDK"), ({"sdk": SDK, "min_system": "0.0.1"}, ABI,
                                 "below the OS floor"), ({"sdk": SDK}, (2, 0), "no first-OS table")]:
            with self.subTest(meta=meta), self.assertRaisesRegex(ValueError, error):
                resolve(ROOT, meta, abi)


class PackageTest(unittest.TestCase):
    def test_signed_round_trip(self):
        meta = {"requires": {"buttons": ["a"], "features": ["3d"]}, "uses": {"buttons": ["x"]}, "display": ["color"]}
        data = blob(meta)
        pkg = ac.parse(data, signed=True)
        info = pkg.info()
        self.assertTrue(pkg.signed)
        self.assertEqual(info["interfaces"]["r3d"], ((1, 0), True))
        self.assertEqual(info["requires"]["actions"], ["confirm"])
        self.assertEqual(info["uses"]["buttons"], ["x"])
        self.assertEqual(info["arch"], ["esp32", "esp32s3"])
        self.assertTrue(ed25519.verify(ed25519.public_key(TEST_SEED), data[:-72], data[-64:]))
        # Developer transport drops the envelope; the requirements stay.
        self.assertEqual(ac.parse(data[:pkg.body_end]).info(), info)
        with self.assertRaisesRegex(ValueError, "signing envelope|signed"):
            ac.parse(data[:pkg.body_end], signed=True)

    def test_manifest_is_validated_on_its_own(self):
        data = bytearray(blob({}, signed=False))
        moff = ac.HEADER.size
        data[moff + 36] = 7  # axes required beyond what is used
        with self.assertRaisesRegex(ValueError, "requirements in the manifest"):
            ac.parse(bytes(data))
        old = bytearray(blob({}, signed=False))
        old[4] = 0  # a pre-release package
        with self.assertRaisesRegex(ValueError, "pre-release"):
            ac.parse(bytes(old))
        self.assertIn("Interfaces required: core 1.0", ac.summary(ac.parse(blob({}, signed=False)).info()))


if __name__ == "__main__":
    unittest.main()

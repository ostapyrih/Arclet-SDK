import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tests/admission"))
sys.path.insert(0, str(ROOT / "sdk/tools"))
import arclet_compat as ac  # noqa: E402
import build  # noqa: E402


class AdmissionMatrixTest(unittest.TestCase):
    def test_every_package_on_every_console(self):
        consoles = build.load("consoles")
        expected = build.load("expected")
        blobs = build.packages()
        self.assertEqual(set(blobs), set(expected))
        for name, blob in blobs.items():
            for console, want in expected[name].items():
                with self.subTest(package=name, console=console):
                    self.assertEqual(build.decide(blob, consoles[console]), want)

    def test_reasons_name_what_is_missing(self):
        consoles, blobs = build.load("consoles"), build.packages()
        info = ac.parse(blobs["needs-x"]).info()
        self.assertEqual(ac.reason(ac.admit(info, consoles["mono-esp32"])), "needs the x button")
        info = ac.parse(blobs["needs-3d"]).info()
        self.assertEqual(ac.reason(ac.admit(info, consoles["mono-esp32"])),
                         "needs the r3d interface, which this system does not have")
        info = ac.parse(blobs["min-os-0.3"]).info()
        self.assertEqual(ac.reason(ac.admit(info, consoles["color-s3"])), "needs Arclet OS 0.3.0 or newer")

    def test_optional_interfaces_do_not_raise_the_floor(self):
        blobs = build.packages()
        plain, optional = ac.parse(blobs["plain"]).info(), ac.parse(blobs["optional-3d"]).info()
        self.assertEqual(plain["os_floor"], optional["os_floor"])
        self.assertEqual(optional["interfaces"]["r3d"], ((1, 0), False))
        newer = ac.parse(blobs["needs-gfx-1.2"]).info()
        self.assertEqual(newer["os_floor"], (0, 3, 0))

    def test_sdk_version_is_provenance_only(self):
        rules = build.policy()
        req = build.requirements({})
        self.assertEqual(ac.os_floor(req["interfaces"], rules), (0, 2, 22))
        info = ac.parse(build.packages()["plain"]).info()
        for sdk in ((0, 2, 0), (0, 9, 0), (3, 0, 0)):
            self.assertIsNone(ac.admit({**info, "sdk": sdk}, build.load("consoles")["mono-esp32"]))

    def test_manifest_round_trip(self):
        for name, blob in build.packages().items():
            if name == "prerelease":
                with self.assertRaisesRegex(ValueError, "pre-release"):
                    ac.parse(blob)
                continue
            pkg = ac.parse(blob)
            fields = {k: v for k, v in pkg.manifest.items()}
            self.assertEqual(ac.pack_manifest(fields), blob[ac.HEADER.size:ac.HEADER.size + ac.MANIFEST_SIZE])


if __name__ == "__main__":
    unittest.main()

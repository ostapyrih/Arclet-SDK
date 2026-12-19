import json
import struct
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tools"))
from arclet_compat import ACMP_SIZE, parse, record, summary
from arcpack import manifest_with_policy
from compatibility import resolve
import ed25519

# Public deterministic test seed, never used by a release or installed SDK.
TEST_SEED = bytes(range(32))


def fixture(meta=None, *, compat=True, signed=True, certificate=False):
    if meta is None:
        meta = {"type": "native", "version": "1.0.0", "requires": {"buttons": ["a"], "axes": 2},
                "uses": {"buttons": ["x"], "axes": 4, "features": ["audio"]}}
    from io import StringIO
    # Generate the real packager's declared-capabilities bytes.
    with patch("builtins.open", return_value=StringIO(json.dumps(meta))):
        manifest, policy, _ = manifest_with_policy("compat-test", "manifest", 0)
    headers = struct.pack("<4sHH5I", b"ACL0", 0, 28, 28, len(manifest), 284, 1, policy)
    segment = struct.pack("<B3xHH6I", 2, 0, 1, 316, 4, 0, 0, 0, 0)
    result = headers + manifest + segment + bytes(4)
    if compat:
        result += record(result, (0, 1, 2), (0, 1, 42), (0, 1, 36))
    if signed:
        pub = ed25519.public_key(TEST_SEED)
        if certificate:
            result += b"ARCC" + bytes(124)
        result += b"ARSG" + pub[:4] + ed25519.sign(TEST_SEED, result)
    return result


class CompatRecordTest(unittest.TestCase):
    def test_signed_artifact_and_derived_capabilities(self):
        for cert in (False, True):
            with self.subTest(cert=cert):
                blob = fixture(certificate=cert)
                pkg = parse(blob, required=True)
                self.assertEqual(pkg.body_end, 320 + ACMP_SIZE)
                info = pkg.compatibility
                self.assertEqual((info["sdk"], info["abi"], info["min_system"], info["os_floor"]),
                                 ("0.1.2", "0.1", "0.1.42", "0.1.36"))
                self.assertEqual(info["requires"], {"axes": 2, "buttons": ["a"], "features": []})
                self.assertEqual(info["uses"], {"axes": 4, "buttons": ["x"], "features": ["audio"]})
                self.assertEqual(info["arch"], ["esp32s3"])
                self.assertEqual(info["display"], ["mono", "color"])
                self.assertIn("declared; verified floor 0.1.36", summary(info))
                self.assertTrue(ed25519.verify(ed25519.public_key(TEST_SEED), blob[:-72], blob[-64:]))
                # Developer transport removes only ARCC/ARSG; the record stays.
                self.assertEqual(parse(blob[:pkg.body_end]).compatibility, info)

    def test_every_named_feature_survives_the_package_check(self):
        # 3D is bit 11; a mask that stopped at 0x7ff refused every 3D build (SDK 0.1.11).
        meta = {"type": "native", "version": "1.0.0", "display": ["color"],
                "requires": {"buttons": ["a"], "features": ["3d"]}, "uses": {"features": ["cloud-files"]}}
        info = parse(fixture(meta), required=True).compatibility
        self.assertEqual(info["requires"]["features"], ["3d"])
        self.assertEqual(info["uses"]["features"], ["cloud-files"])

    def test_legacy_is_locally_readable_but_not_uploadable(self):
        blob = fixture(compat=False)
        self.assertEqual(parse(blob).body_end, 320)
        self.assertIsNone(parse(blob).compatibility)
        self.assertIn("legacy", summary(None))
        with self.assertRaisesRegex(ValueError, "Missing build compatibility"):
            parse(blob, required=True)
        with self.assertRaisesRegex(ValueError, "signing envelope"):
            parse(fixture(signed=False), required=True)

    def test_truncation_and_tampering(self):
        original = fixture()
        for offset in (48, 317, 328, 359):
            blob = bytearray(original)
            blob[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaisesRegex(ValueError, "digest mismatch"):
                parse(blob, required=True)
        with self.assertRaisesRegex(ValueError, "Truncated build compatibility"):
            parse(original[:333], required=True)
        bad = bytearray(original)
        bad[324] = 2
        with self.assertRaisesRegex(ValueError, "Unsupported build compatibility"):
            parse(bad, required=True)

    def test_independent_validation_of_built_capabilities(self):
        raw = bytearray(fixture(signed=False)[:320])
        raw[28 + 14] = 3  # invalid analog axis count regardless of valid ACMP digest
        raw += record(raw, (0, 1, 2), (0, 1, 36), (0, 1, 36))
        with self.assertRaisesRegex(ValueError, "build capabilities"):
            parse(raw)
        info = parse(fixture({"type": "arduboy"}), required=True).compatibility
        self.assertEqual(info["api"], "arduboy")
        self.assertEqual(info["display"], ["mono"])
        self.assertEqual(len(info["requires"]["buttons"]), 6)

    def test_conservative_floor_and_actionable_build_validation(self):
        sdk = json.loads((ROOT / "sdk.json").read_bytes())["version"]
        base = {"sdk": sdk}

        def resolved(extra=None, arch="esp32", **kwargs):
            return resolve(ROOT, {**base, **(extra or {})}, (0, 3), [arch], **kwargs)

        self.assertEqual(resolved()[1:], ((0, 1, 54), (0, 1, 54)))
        self.assertEqual(resolved({"type": "arduboy", "min_system": "0.1.60"})[1:], ((0, 1, 60), (0, 1, 54)))
        self.assertEqual(resolved({"sessions": {}}, arch="esp32s3", server=True, flash=True, stream=True)[1],
                         (0, 1, 54))
        self.assertEqual(resolved({"requires": {"features": ["3d"]}})[1:], ((0, 1, 54), (0, 1, 54)))
        for opts, error in [({"sdk": "0.1.0"}, "exact SDK"), ({"min_system": "0.1.53"}, "below the verified OS floor"),
                            ({"display": []}, "display"), ({"uses": {"axes": True}}, r"uses.axes"),
                            ({"requires": {"features": ["made-up"]}}, r"requires.features"),
                            ({"ram": 1024, "ram_wanted": 1}, "ram_wanted")]:
            with self.subTest(opts=opts), self.assertRaisesRegex(ValueError, error):
                resolved(opts)
        with self.assertRaisesRegex(ValueError, "No verified minimum Arclet OS for target:riscv32"):
            resolved(arch="riscv32")

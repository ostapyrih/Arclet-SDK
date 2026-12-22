from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import arclet_sdk as sdk

ROOT = Path(__file__).resolve().parents[1]


class ManagerTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        env = patch.dict(os.environ, ARCLET_HOME=str(self.root / "home"))
        env.start()
        self.addCleanup(env.stop)
        self.pin = json.loads((ROOT / "sdk.json").read_bytes())["version"]
        self.sdk = sdk.install(self.pin, source=ROOT)

    def test_install(self):
        self.assertEqual(sdk.install(self.pin, source=ROOT), self.sdk)
        self.assertFalse((self.sdk / ".git").exists())
        self.assertFalse((self.sdk / "keys").exists())
        with self.assertRaises(ValueError):
            sdk.install(self.pin, source=ROOT, sha256="0" * 64)
        with self.assertRaises(ValueError):
            sdk.install("9.9.9", source=ROOT)
        self.assertFalse((self.sdk.parent / "9.9.9").exists())

    def test_remove(self):
        folder = self.sdk.parent
        (folder / "9.9.8").mkdir()
        for pin in ("9.9.9", "../sdks", "latest", None):
            with self.assertRaises(ValueError):
                sdk.remove(pin)
        with patch.object(Path, "rename", side_effect=PermissionError()), self.assertRaisesRegex(ValueError, "in use"):
            sdk.remove(self.pin)
        self.assertTrue((self.sdk / "sdk.json").is_file())
        (self.sdk / "sdk.json").chmod(0o444)
        sdk.remove(self.pin)
        self.assertEqual([p.name for p in folder.iterdir()], ["9.9.8"])
        with self.assertRaisesRegex(ValueError, "not installed"):
            sdk.sdk_root(self.pin)
        self.assertEqual(sdk.install(self.pin, source=ROOT), self.sdk)

    @unittest.skipIf(os.name == "nt", "needs links")
    def test_remove_keeps_a_linked_checkout(self):
        outside = self.root / "checkout"
        outside.mkdir()
        (self.sdk.parent / "9.9.9").symlink_to(outside)
        with self.assertRaises(ValueError):
            sdk.remove("9.9.9")
        self.assertTrue(outside.is_dir())

    def test_pin_and_template(self):
        path = self.root / "demo"
        game = sdk.Project.create(path, 'A "quoted" game', pin=self.pin)
        self.assertEqual(game.sdk, self.sdk)
        self.assertEqual(sdk.metadata(path)["name"]["en"], 'A "quoted" game')
        for pin in ("../bad", "latest", "1.2.3", None):
            (path / "game.json").write_text(json.dumps({"id":"demo", "sdk":pin}))
            with self.assertRaises(ValueError):
                sdk.Project.open(path)
        with self.assertRaises(ValueError):
            sdk.game_id("../../outside")

    @unittest.skipUnless(os.getenv("ARCLET_TOOLCHAIN"), "requires Xtensa toolchain")
    def test_parallel_signed_builds(self):
        game = sdk.Project.create(self.root / "demo", pin=self.pin)
        manifest = (game.path / "game.json").read_bytes()
        with ThreadPoolExecutor(max_workers=2) as pool:
            builds = [pool.submit(game.build, output=self.root / str(i)) for i in range(2)]
            blobs = [job.result().read_bytes() for job in builds]
        self.assertEqual(blobs[0], blobs[1])
        self.assertEqual(blobs[0][:4], b"ACL0")
        self.assertEqual(blobs[0][-72:-68], b"ARSG")
        self.assertEqual((game.path / "game.json").read_bytes(), manifest)

    def test_reproducible_archive(self):
        from arclet_sdk.release import export
        zip1, digest1, _ = export(ROOT, self.root / "a")
        zip2, _, _ = export(ROOT, self.root / "b")
        self.assertEqual(zip1.read_bytes(), zip2.read_bytes())
        digest = digest1.read_text().split()[0]
        self.assertEqual(sdk.install(self.pin, archive=zip1, archive_sha256=digest), self.sdk)
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
            sdk.install(self.pin, archive=zip1, archive_sha256="0" * 64)

    def test_archive_does_not_escape(self):
        import hashlib
        from zipfile import ZipFile, ZipInfo
        for name, mode in (("../escape", 0o100644), ("sdk/link", 0o120777)):
            archive = self.root / "malformed.zip"
            with ZipFile(archive, "w") as z:
                entry = ZipInfo(name)
                entry.external_attr = mode << 16
                z.writestr(entry, "never imported")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            with self.assertRaisesRegex(ValueError, "Invalid SDK archive path"):
                sdk.install(self.pin, archive=archive, archive_sha256=digest)
        self.assertFalse((self.sdk.parent / "escape").exists())

    def test_payload_order_ignores_the_path_flavour(self):
        # Windows sorts paths without case; the digest must not depend on it.
        with patch.object(Path, "__lt__", lambda a, b: str(a).casefold() < str(b).casefold()):
            loose = sdk._payload(ROOT, self.root / "loose")
        self.assertEqual(loose, sdk._payload(ROOT, self.root / "exact"))

    def test_two_installers_share_an_immutable_version(self):
        with patch.dict(os.environ, ARCLET_HOME=str(self.root / "clean-cache")):
            with ThreadPoolExecutor(max_workers=2) as pool:
                installed = list(pool.map(lambda _: sdk.install(self.pin, source=ROOT), [1, 2]))
            self.assertEqual(installed[0], installed[1])

    def test_published_install(self):
        from io import BytesIO
        from arclet_sdk.release import export
        zipfile, receipt, payload = export(ROOT, self.root / "release")
        catalog={self.pin:("1.2.3",receipt.read_text().split()[0],payload.read_text().strip())}
        with patch.dict(os.environ, ARCLET_HOME=str(self.root / "downloaded-sdk")), \
                patch.dict(sdk.RELEASES,catalog), \
                patch("urllib.request.urlopen") as get:
            get.return_value = BytesIO(zipfile.read_bytes())
            dest = sdk.install_published(self.pin)
            self.assertEqual(dest.name, self.pin)
            self.assertTrue(get.call_args.args[0].endswith(f"/v1.2.3/arclet-sdk-{self.pin}.zip"))
            self.assertEqual(dest, sdk.install_published(self.pin))
            get.assert_called_once()
        with patch("urllib.request.urlopen") as get:
            with self.assertRaisesRegex(ValueError, "release catalog"):
                sdk.install_published("9.9.9")
            get.assert_not_called()

    def test_published_install_rejects_corrupt_archive(self):
        from io import BytesIO
        with patch.dict(os.environ, ARCLET_HOME=str(self.root / "corrupted")), \
                patch("urllib.request.urlopen", return_value=BytesIO(b"not SDK")):
            with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                sdk.install_published("0.1.0")


    def test_public_baseline_is_unchanged(self):
        self.assertEqual(sdk.DEFAULT_VERSION, "0.1.0")
        self.assertEqual(sdk.RELEASES["0.1.0"], (
            "0.1.1",
            "2a36b2de56c4d5afdd4973f1810704afd3597f33889a7ef0422f9949851b9cbb",
            "9fcb396712d2fba3f942d6a685675654f901d4920b0e219596070b2f0c5fcd28"))

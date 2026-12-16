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
        self.pin = sdk.DEFAULT_VERSION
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

    def test_pin_and_template(self):
        path = self.root / "demo"
        game = sdk.Project.create(path, 'A "quoted" game')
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
        game = sdk.Project.create(self.root / "demo")
        manifest = (game.path / "game.json").read_bytes()
        with ThreadPoolExecutor(max_workers=2) as pool:
            builds = [pool.submit(game.build, output=self.root / str(i)) for i in range(2)]
            blobs = [job.result().read_bytes() for job in builds]
        self.assertEqual(blobs[0], blobs[1])
        self.assertEqual(blobs[0][:4], b"ACL0")
        self.assertEqual(blobs[0][-72:-68], b"ARSG")
        self.assertEqual((game.path / "game.json").read_bytes(), manifest)

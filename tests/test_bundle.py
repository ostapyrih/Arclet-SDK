import io
import json
import os
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import arclet_sdk as sdk
from arclet_sdk import bundle

ROOT = Path(__file__).resolve().parents[1]


class BundleTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        env = patch.dict(os.environ, ARCLET_HOME=str(self.root / "home"))
        env.start()
        self.addCleanup(env.stop)
        self.pin = json.loads((ROOT / "sdk.json").read_bytes())["version"]
        sdk.install(self.pin, source=ROOT)
        self.game = sdk.Project.create(self.root / "demo", pin=self.pin).path

    def test_clean_copies_have_one_digest(self):
        first = bundle.export(self.game)
        copy = self.root / "elsewhere/copy"
        shutil.copytree(self.game, copy, copy_function=shutil.copyfile)
        for name in ("build/demo.arc", "studio/database.json", ".git/config", "__pycache__/x.pyc", ".env",
                     "release.key", "old.arcb"):
            path = copy / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("local")
        (copy / "main.cpp").chmod(0o755)
        os.utime(copy / "game.json", (1, 1))
        second = bundle.export(copy)
        self.assertEqual(first.digest, second.digest)
        self.assertEqual(set(second.files), {p.name for p in self.game.iterdir()})
        (copy / "main.cpp").write_text("// changed")
        self.assertNotEqual(first.digest, bundle.export(copy).digest)

    def test_round_trip(self):
        made = bundle.export(self.game)
        path = made.write(self.root / "out")
        self.assertEqual(path.name, "demo-0.1.0.arcb")
        read = bundle.load(path)
        self.assertEqual(read.summary(), made.summary())
        out = read.extract(self.root / "imported")
        self.assertEqual({p.name: p.read_bytes() for p in out.iterdir()},
                         {p.name: p.read_bytes() for p in self.game.iterdir()})
        self.assertEqual(bundle.export(out).digest, made.digest)
        with self.assertRaises(FileExistsError):
            read.extract(out)

    def repack(self, edit=lambda files: None, **entry):
        with zipfile.ZipFile(io.BytesIO(bundle.export(self.game).blob)) as source:
            files = {e.filename: source.read(e) for e in source.infolist()}
        edit(files)
        out = io.BytesIO()
        with zipfile.ZipFile(out, "w", **entry) as target:
            for name, data in files.items():
                target.writestr(name, data)
        return out.getvalue()

    def test_rejects_other_bytes(self):
        good = bundle.export(self.game).blob
        bad = {
            "timestamps": self.repack(),
            "compressed": self.repack(compression=zipfile.ZIP_DEFLATED),
            "outside": self.repack(lambda f: f.update({"../x": b""})),
            "absolute": self.repack(lambda f: f.update({"/x": b""})),
            "case": self.repack(lambda f: f.update({"MAIN.cpp": b""})),
            "folder": self.repack(lambda f: f.update({"main.cpp/x": b""})),
            "no index": self.repack(lambda f: f.pop("arcb.json")),
            "bad index": self.repack(lambda f: f.update({"arcb.json": b"[]"})),
            "no manifest": self.repack(lambda f: f.pop("game.json")),
            "trailing": good + b"x",
            "prefix": b"x" + good,
            "flipped": good.replace(b"game_main", b"game_nain", 1),
            "empty": b"",
        }
        for name, blob in bad.items():
            with self.subTest(name), self.assertRaises(ValueError):
                bundle.load(blob)

    def test_export_limits(self):
        with patch.object(bundle, "MAX_BYTES", 10), self.assertRaisesRegex(ValueError, "limited"):
            bundle.export(self.game)
        meta = sdk.metadata(self.game)
        for number in ("1.0", "01.0.0", 1, None):
            (self.game / "game.json").write_text(json.dumps(dict(meta, version=number)))
            with self.assertRaisesRegex(ValueError, "version"):
                bundle.export(self.game)
        (self.game / "game.json").write_text(json.dumps(meta))
        try:
            (self.game / "link.h").symlink_to(self.root / "home")
        except OSError:
            return
        with self.assertRaisesRegex(ValueError, "links"):
            bundle.export(self.game)

    def test_build_uses_only_the_pinned_payload(self):
        made = bundle.export(self.game)
        with patch.dict(sdk.RELEASES, clear=True):
            self.assertFalse(bundle.published(made))
        with patch.dict(sdk.RELEASES, {self.pin: ("x", "", made.index["sdk"]["sha256"])}):
            self.assertTrue(bundle.published(made))
        with patch.object(sdk.Project, "build", return_value="package") as build:
            self.assertEqual(made.build(self.root / "out", target="esp32s3"), "package")
        build.assert_called_once_with(output=self.root / "out", target="esp32s3")
        (sdk.sdk_root(self.pin) / "SHA256").write_text("0" * 64)
        with self.assertRaisesRegex(ValueError, "payload"):
            made.build(self.root / "out")

    @unittest.skipUnless(os.getenv("ARCLET_TOOLCHAIN"), "requires Xtensa toolchain")
    def test_one_target(self):
        made = bundle.export(self.game)
        first = made.build(self.root / "a", target="esp32s3").read_bytes()
        self.assertEqual(first, made.build(self.root / "b", target="esp32s3").read_bytes())
        self.assertLess(len(first), made.build(self.root / "c").stat().st_size)
        with self.assertRaises(Exception):
            made.build(self.root / "d", target="linux-x86_64")


if __name__ == "__main__":
    unittest.main()

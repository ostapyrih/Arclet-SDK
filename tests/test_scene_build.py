import importlib.util
import json
from pathlib import Path
import shutil
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("scene_build", ROOT / "sdk/tools/scene_build.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)


class SceneBuildTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.out = Path(work.name)
        self.game = shutil.copytree(ROOT / "sdk/examples/scene-run", self.out / "game")

    def change(self, name, edit):
        path = self.game / name
        data = json.loads(path.read_bytes())
        edit(data)
        path.write_text(json.dumps(data))

    def test_build_only_in_output(self):
        files = compiler.prepare(self.game, self.out)
        self.assertEqual([Path(p).name for p in files], ["scene_data.cpp", "menu.cpp", "play.cpp"])
        self.assertFalse(list(self.game.rglob("scene_data.*")))
        source = (self.out / "scene_data.cpp").read_text()
        self.assertIn("marker.hint", source)
        self.assertNotIn(".json", source)
        compiler.prepare(self.game, self.out)
        self.assertEqual(source, (self.out / "scene_data.cpp").read_text())

    def test_visibility(self):
        path = "scenes/level.scene.json"
        compiler.prepare(self.game, self.out)
        self.assertNotIn(",false}", (self.out / "scene_data.cpp").read_text())
        # Everything under a hidden object is hidden, also what its prefab brings.
        self.change(path, lambda d: d["objects"].append(
            dict(id="under", name="Under", components=[], parent=d["objects"][0]["id"], prefab="pickup")))
        self.change(path, lambda d: d["objects"][0].update(visible=False))
        compiler.prepare(self.game, self.out)
        source = (self.out / "scene_data.cpp").read_text()
        self.assertEqual(source.count(",false}"), 3)
        self.change(path, lambda d: d["objects"][0].update(visible=1))
        with self.assertRaisesRegex(ValueError, "invalid object"):
            compiler.prepare(self.game, self.out)

    def test_native_authoring_only(self):
        self.change("studio.json", lambda d: d.pop("runtime"))
        self.assertEqual(compiler.prepare(self.game, self.out), [])
        self.assertFalse((self.out / "scene_data.h").exists())

    def test_typed_fields(self):
        for name, value in [("speed", True), ("speed", 2**31), ("enabled", 1), ("target", "title")]:
            with self.subTest(field=name), self.assertRaises(ValueError):
                path = self.game / "scenes/level.scene.json"
                original = path.read_bytes()
                try:
                    self.change("scenes/level.scene.json",
                                lambda d: d["objects"][0]["components"][1]["values"].update({name: value}))
                    compiler.prepare(self.game, self.out)
                finally:
                    path.write_bytes(original)

    def test_cycles_and_duplicate_keys(self):
        self.change("prefabs/pickup.prefab.json", lambda d: d["objects"][0].update(prefab="pickup"))
        with self.assertRaisesRegex(ValueError, "recursive prefab"):
            compiler.prepare(self.game, self.out)
        (self.game / "studio.json").write_text('{"schema":1,"schema":1}')
        with self.assertRaisesRegex(ValueError, "duplicate key"):
            compiler.prepare(self.game, self.out)

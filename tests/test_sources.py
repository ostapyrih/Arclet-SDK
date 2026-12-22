"""Which files of a project are compiled, and what a link error with C files says."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sdk/tools"))
import build_game  # noqa: E402


class Sources(unittest.TestCase):
    def tree(self, *names):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        for name in names:
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).touch()
        return root

    def names(self, root, kind):
        return [Path(p).relative_to(root).as_posix() for p in build_game.game_sources(str(root), kind)]

    def test_nested_sources_are_compiled(self):
        root = self.tree("main.cpp", "lib/a.c", "lib/deep/b.cpp", "lib/tests/c.c", "lib/a.h", "server/s.cpp",
                         "tests/t.cpp", "build/x.c", ".git/y.c", "studio/z.cpp")
        self.assertEqual(self.names(root, "native"), ["lib/a.c", "lib/deep/b.cpp", "lib/tests/c.c", "main.cpp"])

    def test_a_sketch_follows_arduino(self):
        root = self.tree("game.cpp", "src/a.cpp", "src/deep/b.c", "extras/c.cpp")
        self.assertEqual(self.names(root, "arduboy"), ["game.cpp", "src/a.cpp", "src/deep/b.c"])

    def test_scripts_of_scenes_are_compiled_once(self):
        with tempfile.TemporaryDirectory() as work, patch.object(build_game, "BUILD", work):
            sources = build_game.prepare_project(Path(build_game.ROOT) / "sdk/examples/scene-run")[-1]
        names = [Path(p).name for p in sources]
        self.assertEqual(len(names), len(set(names)), names)
        self.assertIn("scene_data.cpp", names)

    def test_c_files_get_a_useful_message(self):
        report = "import sys; sys.exit(\"main.o: undefined reference to `fopen'\")"
        with self.assertRaisesRegex(SystemExit, "fopen: games have no C files.*arc_resource_open"):
            build_game.link([sys.executable, "-c", report])
        with self.assertRaisesRegex(SystemExit, "build_game: failed"):
            build_game.link([sys.executable, "-c", "import sys; sys.exit(\"undefined reference to `gone'\")"])


if __name__ == "__main__":
    unittest.main()

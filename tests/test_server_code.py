import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("clang++") and shutil.which("wasm-ld"), "needs clang++ and wasm-ld")
class ServerCode(unittest.TestCase):
    def test_examples_build_without_imports(self):
        # The same flags as a game build, so that both stay in step.
        flags = re.search(r'"-c",\s*("-std.*?), "-I"', (ROOT / "sdk/tools/build_game.py").read_text()).group(1)
        flags = re.findall(r'"([^"]+)"', flags)
        self.assertIn("-std=c++20", flags)
        for source in sorted(ROOT.glob("sdk/examples/*/server/*.cpp")):
            with self.subTest(source.parent.parent.name), tempfile.TemporaryDirectory() as tmp:
                obj, wasm = Path(tmp, "server.o"), Path(tmp, "server.wasm")
                subprocess.run(["clang++", "--target=wasm32", "-c", *flags, "-Wall", "-Werror", "-I", ROOT / "sdk/include",
                                source, "-o", obj], check=True)
                subprocess.run(["wasm-ld", "--no-entry", "--strip-all", "--max-memory=1048576", obj, "-o", wasm], check=True)
                self.assertLess(wasm.stat().st_size, 1 << 20)
                imports = wasm.read_bytes()[8:]
                self.assertNotEqual(imports[self.section(imports, 1)], 2)

    @staticmethod
    def section(data, count):
        """The offset of the section after the first `count` ones."""
        at = 0
        for _ in range(count):
            at, size, shift = at + 1, 0, 0
            while True:
                byte = data[at]
                at, size, shift = at + 1, size | (byte & 127) << shift, shift + 7
                if byte < 128:
                    break
            at += size
        return at

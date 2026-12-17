from pathlib import Path
import hashlib
import runpy
import struct
import unittest

build = runpy.run_path(str(Path(__file__).resolve().parents[1] / "tools/achievement-declarations.py"))["build_declarations"]


class DeclarationTest(unittest.TestCase):
    def fixture(self):
        blob = bytearray(284)
        blob[:4] = b"ACL0"
        struct.pack_into("<II", blob, 8, 28, 256)
        blob[28:32] = b"ARCM"
        struct.pack_into("<I", blob, 36, 0x010203)
        blob[76:82] = b"sample"
        return blob

    def test_exact_package_and_normalized_order(self):
        package = self.fixture()
        defs = [{"id":"last","title":"Відкрити","goal":20},{"id":"first","title":"First"}]
        from_source = {"id":"sample","version":"1.2.3","achievements":defs}
        d = build(from_source, package)
        self.assertEqual(d["version"], 0x010203)
        self.assertEqual(d["sha512"], hashlib.sha512(package).hexdigest())
        self.assertEqual([(a["id"],a["goal"]) for a in d["achievements"]], [("first",1),("last",20)])
        package[-1] = 5
        self.assertNotEqual(d["sha512"], build(from_source, package)["sha512"])

    def test_mismatch_and_duplicate_rejected(self):
        package = self.fixture()
        with self.assertRaisesRegex(ValueError, "does not match"):
            build({"id":"sample","version":"1.3.2"}, package)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            build({"id":"sample","version":"1.2.3","achievements":[{"id":"a","title":"A"}]*2}, package)


if __name__ == "__main__":
    unittest.main()

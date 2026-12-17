import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tools"))
from services import flags, header


class ServiceFlagsTest(unittest.TestCase):
    def test_retired_game_records_are_not_emitted(self):
        for value in (True, False):
            with self.assertRaisesRegex(ValueError, r"services\.storage was retired"):
                flags({"storage": value})
        with tempfile.TemporaryDirectory() as output:
            header({"sessions": {"max_players": 4}, "server": "game.cpp",
                    "services": {"runtime": False, "awards": True}}, output)
            self.assertEqual((Path(output) / "arclet_services.h").read_text(),
                             "#pragma once\n#define ARCLET_SERVICE_MATCHES 1\n"
                             "#define ARCLET_SERVICE_RUNTIME 0\n#define ARCLET_SERVICE_AWARDS 1\n")

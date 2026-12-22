import copy
from contextlib import redirect_stdout
import io
import json
import os
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

import arclet_sdk as sdk

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tools"))
import arclet_compat
from arcpack import _manifest
from detection import linked_usage, report, server_exports, with_usage
import ed25519


class DetectionTest(unittest.TestCase):
    def test_sessions_checkpoint_option_is_not_accepted(self):
        meta = {"server": "server/main.cpp", "sessions": {
            "max_players": 8, "player_create": True, "relay": False, "wasm": True,
        }}
        _, policy, _ = _manifest("example", meta, 0, None, False)
        self.assertEqual(policy, 0x53010805)
        for value in (False, True):
            with self.assertRaisesRegex(ValueError, "invalid sessions policy"):
                _manifest("example", {**meta, "sessions": {**meta["sessions"], "save": value}}, 0, None, False)
    def test_only_known_text_markers_can_contribute(self):
        names = ["audio", "rumble", "buttons_65535", "dynamic", "net", "sd", "world",
                 "sessions", "local", "match", "networkStatus", "achievement", "services"]
        usage = linked_usage([("__arclet_v1_" + tag + "_1", 0, 3) for tag in names], 3)
        self.assertEqual(usage[1], 65535)
        self.assertEqual(usage[0], {"dynamic", "sessions", "local", "match", "networkStatus", "achievement", "services"})
        self.assertEqual(linked_usage([("__arclet_v1_audio_3", 0, 4), ("__arclet_v1_buttons_99999_2", 0, 3),
                                       ("__arclet_v1_audio_bad", 0, 3), ("snd_note", 0, 3)], 3), (set(), 0))
        meta = {"requires": {"buttons": ["a"], "features": ["audio"]}, "uses": {"axes": 2}}
        original = copy.deepcopy(meta)
        result = with_usage(meta, {"esp32": usage})
        self.assertEqual(meta, original)
        self.assertEqual(result["requires"], meta["requires"])
        self.assertEqual(result["uses"]["axes"], 2)
        # Linked reads add the buttons outside the core actions, never an interface.
        self.assertEqual(set(result["uses"]["buttons"]), set(arclet_compat.BUTTONS) - {"up", "down", "left", "right", "a", "b"})
        self.assertNotIn("features", result["uses"])
        manifest, _, _ = _manifest("check", result, 0, None, False)
        info = arclet_compat.parse_manifest(manifest)
        output = io.StringIO()
        with redirect_stdout(output):
            report(result, {"esp32": usage}, {**info, "abi": (1, 0), "arch": ["esp32"], "server": False}, "RAM", None)
        for text in ("Dynamic button mask", "local, match, sessions", "Interfaces required", "Input required"):
            self.assertIn(text, output.getvalue())

    def test_default_and_explicit_declarations_survive(self):
        for meta in ({}, {"type": "arduboy"}, {"uses": {"buttons": ["x"], "features": ["net"]},
                                             "net": {"hosts": ["example.org"]}, "ram": 100, "ram_wanted": 200}):
            self.assertEqual(_manifest("check", meta, 0, None, False),
                             _manifest("check", with_usage(meta, {}), 0, None, False))
        with self.assertRaisesRegex(ValueError, "uses.buttons"):
            with_usage({"uses": {"buttons": "a"}}, {})
        with self.assertRaisesRegex(ValueError, "net"):
            _manifest("check", with_usage({"net": {"hosts": ["example.org"]}},
                                         {"esp32": ({"networkStatus"}, 0)}), 0, None, False)

    def test_exports_are_advisory_function_names_not_string_matches(self):
        magic = b"\0asm\1\0\0\0"
        self.assertEqual(server_exports(magic + b"\0\x09arc_event"), set())
        self.assertEqual(server_exports(magic + b"\x07\x0d\1\x09arc_event\2\0"), set())
        self.assertEqual(server_exports(magic + b"\x07\x0d\1\x09arc_event\0\0"), {"arc_event"})
        for bad in (b"\x07\x81", b"\x07\x01\1", b"\x07\xff\xff\xff\xff\x7f"):
            self.assertIsNone(server_exports(magic + bad))


@unittest.skipUnless(os.getenv("ARCLET_TOOLCHAIN"), "requires Xtensa toolchain")
class LinkedBuildTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        env = patch.dict(os.environ, ARCLET_HOME=str(self.root / "home"), ARCLET_SIGN_CERT="", ARCLET_SIGN_KEY="")
        env.start()
        self.addCleanup(env.stop)
        self.pin = json.loads((ROOT / "sdk.json").read_bytes())["version"]
        sdk.install(self.pin, source=ROOT)

    def test_per_target_signed_packages_and_dead_helpers(self):
        project = self.root / "probe"
        project.mkdir()
        meta = {"id": "probe", "sdk": self.pin, "requires": {"buttons": ["a"]},
                "uses": {"buttons": ["l1"]}}
        manifest = project / "game.json"
        manifest.write_text(json.dumps(meta))
        (project / "dead.cpp").write_text("""
#include <arclet/arclet.h>
void unreachable() { if (arc::pressed(ARC_BTN_Y)) arc::rumble(10); }
""")
        (project / "probe.cpp").write_text("""
#include <arclet/arclet.h>
volatile uint16_t dyn = ARC_BTN_B;
extern "C" int game_main(const ArcSys *) {
  if (false) arc::rumble(1);
  if (arc::held(ARC_BTN_A | ARC_BTN_X)) arc::note(0, 0, 440, 2, 20);
  if (arc::released(ARC_BTN_R3)) return arc::networkStatus();
#if __XTENSA_MARCH_LATEST >= 270000
  if (arc::repeat(ARC_BTN_R2)) return 3;
#endif
  return arc::pressed(dyn);
}
""")
        game = sdk.Project.open(project)
        for target, targets in ((None, ["esp32", "esp32s3"]), ("esp32", ["esp32"]), ("esp32s3", ["esp32s3"])):
            blob = game.build(output=self.root / f"out-{target}", target=target).read_bytes()
            self.assertEqual(manifest.read_text(), json.dumps(meta))
            info = arclet_compat.parse(blob, signed=True).info()
            self.assertEqual(info["arch"], targets)
            self.assertEqual(info["requires"]["actions"], ["confirm"])
            self.assertEqual(info["requires"]["buttons"], [])
            self.assertEqual(set(info["uses"]["buttons"]),
                             {"l1", "x", "r3"} | ({"r2"} if "esp32s3" in targets else set()))
            self.assertNotIn(b"__arclet_v1_", blob)
            pub = bytes.fromhex((sdk.home() / "keys/dev.pub").read_text().strip())
            self.assertTrue(ed25519.verify(pub, blob[:-72], blob[-64:]))
        meta["requires"]["features"] = ["3d"]
        manifest.write_text(json.dumps(meta))
        updated = arclet_compat.inspect(game.build(), signed=True)
        self.assertEqual(updated["interfaces"]["r3d"], ((1, 0), True))

    def test_bss_follows_the_data_segment(self):
        # Zeroed arrays only: .data is empty. Then data plus a strictly aligned array.
        for name, source in (("zeroed", "int box[8];"), ("aligned", "alignas(16) int box[8]; volatile int seed = 5;")):
            project = self.root / name
            project.mkdir()
            (project / "game.json").write_text(json.dumps({"id": name, "sdk": self.pin}))
            (project / "main.cpp").write_text(f"""
#include <arclet/system_api.h>
{source}
extern "C" int game_main(const ArcSys *s) {{ return ++box[s->core->millis() & 7]{" + seed" if name == "aligned" else ""}; }}
""")
            blob = sdk.Project.open(project).build().read_bytes()
            segments, count = struct.unpack_from("<II", blob, 16)
            for i in range(count):
                fields = struct.unpack_from("<B3xHHIIIIII", blob, segments + i * 32)
                offset, text, data, bss, _, relocs = fields[3:]
                at = offset + text + data
                words = struct.unpack_from(f"<{relocs}I", blob, at)
                targets = [struct.unpack_from("<I", blob, offset + (w & 0x3fffffff))[0] for w in words
                           if w & 1 << 30 and not w >> 31]
                self.assertTrue(targets)
                self.assertTrue(all(t + 4 <= data + bss for t in targets), (name, targets, data, bss))
                self.assertGreaterEqual(bss, 32)

    @unittest.skipUnless(shutil.which("clang++") and shutil.which("wasm-ld"), "requires wasm32 clang/lld")
    def test_real_wasm_and_policies(self):
        for example, expected in (("session-lab", "sessions"),):
            game = sdk.Project.open(ROOT / "sdk/examples" / example)
            package = game.build(output=self.root / example)
            info = arclet_compat.inspect(package, signed=True)
            self.assertTrue(info["server"])
            self.assertEqual(info["interfaces"]["online"], ((1, 1), True))
            self.assertEqual(info["min_os"], (0, 2, 22))
            module = package.with_name(game.id + ".server.wasm").read_bytes()
            self.assertEqual(module[:8], b"\0asm\1\0\0\0")
            self.assertNotIn(module[:64], package.read_bytes())

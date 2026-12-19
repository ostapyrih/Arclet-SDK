"""Build the fixture packages as real .arc bytes (unsigned) and run the Python rule.

    python3 build.py OUT_DIR      # writes NAME.arc for each package and consoles.json

Other implementations load the same bytes and profiles and must give expected.json.
"""
import json
from pathlib import Path
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "tools"))
import arclet_compat as ac  # noqa: E402
from compatibility import requirements  # noqa: E402


def load(name):
    return json.loads((HERE / f"{name}.json").read_bytes())


def policy():
    rules = json.loads((HERE.parents[1] / "compatibility.json").read_bytes())
    for name, rows in load("future")["interfaces"].items():
        rules["interfaces"].setdefault(name, {}).update(rows)
    return rules


def package(name, spec, rules):
    meta = spec["meta"]
    req = requirements(meta)
    floor = ac.os_floor(req["interfaces"], rules)
    minimum = max(floor, ac.version(meta["min_system"], "min_system")) if "min_system" in meta else floor
    manifest = ac.pack_manifest({**req, "kind": "game", "version": (1, 0, 0), "sdk": (0, 2, 0), "min_os": minimum,
                                 "os_floor": floor, "preview": (0, 0, 0), "id": name[:27], "title_en": name,
                                 "title_uk": name, "author": "fixture"})
    segments = spec.get("segments", [["esp32", [1, 0]], ["esp32s3", [1, 0]]])
    table_off = ac.HEADER.size + len(manifest)
    body = table_off + len(segments) * ac.SEGMENT.size
    table = b"".join(ac.SEGMENT.pack(ac.ARCH_ID[arch], *abi, body + 4 * i, 4, 0, 0, 0, 0)
                     for i, (arch, abi) in enumerate(segments))
    header = ac.HEADER.pack(ac.ARC_MAGIC, spec.get("format", ac.FORMAT), ac.HEADER.size, ac.HEADER.size,
                            len(manifest), table_off, len(segments), 0)
    return header + manifest + table + bytes(4 * len(segments))


def packages():
    rules = policy()
    return {name: package(name, spec, rules) for name, spec in load("packages").items()}


def decide(blob, console):
    try:
        info = ac.parse(blob).info()
    except ValueError as error:
        if str(error) == ac.REASONS["format"]:
            return "format"
        raise
    result = ac.admit(info, console)
    return "fits" if result is None else result[0]


if __name__ == "__main__":
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name, blob in packages().items():
        (out / f"{name}.arc").write_bytes(blob)
    (out / "consoles.json").write_bytes((HERE / "consoles.json").read_bytes())
    (out / "expected.json").write_bytes((HERE / "expected.json").read_bytes())

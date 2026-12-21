"""Generate (or verify) the offline SDK admission policy bundled by Arclet-Network."""
import argparse
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tools"))
from arclet_compat import INTERFACES, iface_version, version  # noqa: E402

def export(source):
    def packed(s):
        a,b,c = version(s, "minimum Arclet OS")
        return a << 16 | b << 8 | c

    admit = source["game_admission"]
    pins = admit["supported_sdks"]
    if (not pins or len(set(pins)) != len(pins) or admit["preferred_sdk"] not in pins
            or sorted(pins, key=lambda pin: version(pin, "game SDK", 65535)) != pins):
        raise ValueError("expected unique ordered SDK versions and an admitted preferred SDK")
    return {
        "schema": 1,
        "native_abi": iface_version(source["abi"]),
        "base_os": packed(source["base"]),
        **admit,
        "interfaces": {str(INTERFACES[name]): {
            str(major << 8 | minor): packed(first)
            for tag, first in table.items() for major, minor in [iface_version(tag)]
        } for name, table in source["interfaces"].items()},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail if any consumer copy differs")
    parser.add_argument("--network", type=Path, required=True, help="Arclet-Network checkout")
    args = parser.parse_args()
    source = json.loads((ROOT / "sdk/compatibility.json").read_text(encoding="utf-8"))
    wire = json.dumps(export(source), sort_keys=True, indent=2) + "\n"
    dest = args.network / "server/game_admission.json"
    if not args.check:
        dest.write_bytes(wire.encode("utf-8"))
    elif not dest.is_file() or dest.read_bytes() != wire.encode("utf-8"):
        sys.exit(f"SDK admission policy out of date: {dest}")


if __name__ == "__main__":
    main()

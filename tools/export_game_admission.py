"""Generate (or verify) the offline SDK admission policy bundled by each consumer."""
import argparse
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sdk/tools"))
from arclet_compat import INTERFACES, iface_version, version  # noqa: E402

PYTHON = '''
def require_sdk(pin):
    if not isinstance(pin, str) or pin not in POLICY["supported_sdks"]:
        versions = " or ".join(POLICY["supported_sdks"])
        raise ValueError(f"New uploads require game SDK {versions} (Arclet ABI {ABI_TEXT}). "
                         "Rebuild and upload the new .arc.")


def check(pin, abi, minimum, floor, required_interfaces):
    require_sdk(pin)
    if tuple(abi) != tuple(POLICY["native_abi"]):
        raise ValueError(f"package ABI {'.'.join(map(str, abi))} is not {ABI_TEXT}; rebuild with Arclet SDK {CURRENT_SDK}")
    # Pack version fields the same way as the wire format, preserving order.
    def packed(v):
        return v[0] << 16 | v[1] << 8 | v[2]
    first = POLICY["base_os"]
    for ident, requested in required_interfaces:
        available = POLICY["interfaces"].get(str(ident), {})
        versions = [int(v) for v in available if int(v) >> 8 == requested >> 8 and int(v) >= requested]
        if not versions:
            raise ValueError(f"unsupported required Arclet interface {ident} ({requested >> 8}.{requested & 255})")
        first = max(first, available[str(min(versions))])
    if packed(floor) < first or packed(minimum) < packed(floor):
        raise ValueError("invalid minimum Arclet OS version or compatibility floor")
'''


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
    parser.add_argument("--cli", type=Path, help="Arclet-CLI checkout")
    parser.add_argument("--network", type=Path, help="Arclet-Network checkout")
    parser.add_argument("--store", type=Path, help="Arclet-Store checkout")
    args = parser.parse_args()
    if not (args.cli or args.network or args.store):
        parser.error("select at least one consumer checkout")
    source = json.loads((ROOT / "sdk/compatibility.json").read_text(encoding="utf-8"))
    wire = json.dumps(export(source), sort_keys=True, indent=2) + "\n"
    py = ('"""Generated from Arclet-SDK sdk/compatibility.json by tools/export_game_admission.py. Do not edit."""\n\n'
          + "POLICY = " + wire + 'CURRENT_SDK = POLICY["preferred_sdk"]\nABI_TEXT = ".".join(map(str, POLICY["native_abi"]))\n'
          + PYTHON)
    for repo, name, data in (
        (args.cli, "arclet_cli/game_admission.py", py),
        (args.network, "server/game_admission.json", wire),
        (args.store, "tools/game_admission.py", py),
    ):
        if repo is None:
            continue
        dest = repo / name
        if args.check:
            if not dest.is_file() or dest.read_bytes() != data.encode("utf-8"):
                sys.exit(f"SDK admission policy out of date: {dest}")
        else:
            dest.write_bytes(data.encode("utf-8"))


if __name__ == "__main__":
    main()

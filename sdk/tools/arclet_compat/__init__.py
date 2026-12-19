"""Read the compatibility record of an Arclet game without running it.

Format validation and the ACMP hash bind the report to the artifact bytes.
This is not a signature trust check, nor remote compiler attestation.
"""
from dataclasses import dataclass
import hashlib
import hmac
from pathlib import Path
import re
import struct

HEADER = struct.Struct("<4sHH5I")
SEGMENT = struct.Struct("<B3xHH6I")
ACMP_FIELDS = struct.Struct("<4sHH3H3H3HH")
ACMP_SIZE = ACMP_FIELDS.size + 32
SCHEMA = 1
BUTTONS = dict(zip(("up", "down", "left", "right", "a", "b", "x", "y", "l1", "r1", "l2", "r2",
                    "start", "select", "l3", "r3"), (1 << n for n in range(16))))
FEATURES = dict(zip(("audio", "net", "sd", "rumble", "local", "match", "server", "world", "sessions", "cloud-database", "cloud-files", "3d"),
                    (1 << n for n in range(12))))
ARCH = {1: "esp32", 2: "esp32s3", 3: "riscv32", 128: "wasm"}
SEMVER = re.compile(r"(?:0|[1-9][0-9]{0,4})\.(?:0|[1-9][0-9]{0,4})\.(?:0|[1-9][0-9]{0,4})\Z")


def version(text, field, limit):
    if not isinstance(text, str) or not SEMVER.fullmatch(text):
        raise ValueError(f"{field} must be an exact version, e.g. 0.1.36")
    parts = tuple(map(int, text.split(".")))
    check_version(parts, field, limit)
    return parts


def check_version(parts, field, limit):
    if not any(parts) or max(parts) > limit:
        raise ValueError(f"{field} must be nonzero with version components at most {limit}")


def text(parts):
    return ".".join(map(str, parts))


def digest(prefix, fields):
    hasher = hashlib.sha256(prefix)
    hasher.update(fields)
    return hasher.digest()


def record(body, sdk, minimum, floor):
    """Return the extension to append before signing an ordinary ACL0 body."""
    check_version(sdk, "SDK version", 65535)
    check_version(minimum, "minimum OS", 255)
    check_version(floor, "automatic OS floor", 255)
    if minimum < floor:
        raise ValueError(f"min_system cannot be below the verified OS floor {text(floor)}")
    fields = ACMP_FIELDS.pack(b"ACMP", SCHEMA, ACMP_SIZE, *sdk, *minimum, *floor, int(minimum > floor))
    return fields + digest(body, fields)


def named(mask, choices):
    return [name for name, bit in choices.items() if mask & bit]


@dataclass(frozen=True)
class Package:
    body_end: int  # includes ACMP when present; excludes signing envelope
    compatibility: dict | None  # None means legacy, not universally compatible


def parse(package, *, required=False, allow_system=False):
    """Validate the common envelope; require ACMP + a signature envelope for uploads."""
    if len(package) < HEADER.size:
        raise ValueError("Invalid Arclet package: truncated header")
    magic, fmt, hsize, manifest, msize, table, count, _ = HEADER.unpack_from(package)
    if ((magic, fmt, hsize, manifest, msize, table) != (b"ACL0", 0, 28, 28, 256, 284)
            or not 1 <= count <= 4 or table + count * SEGMENT.size > len(package)):
        raise ValueError("Invalid Arclet package: expected ACL0 manifest and segment table")
    kind, = struct.unpack_from("<I", package, table - 4)
    if package[manifest:manifest + 8] != b"ARCM\0\0\0\1" or (
            kind != 0 and (required or not allow_system or kind != 1)):
        raise ValueError("Expected an ordinary Arclet game package")
    end = table + count * SEGMENT.size
    architectures = []
    abi = None
    for i in range(count):
        offset = table + i * SEGMENT.size
        arch, major, minor, start, code, data, bss, entry, relocs = SEGMENT.unpack_from(package, offset)
        if arch not in ARCH or ARCH[arch] in architectures or start != end or not code:
            raise ValueError("Invalid Arclet package: segment architecture or range")
        end = (start + code + data + 4 * relocs + 3) & ~3
        if end > len(package):
            raise ValueError("Invalid Arclet package: truncated segment")
        if arch == 128:
            if not 8 <= code <= 65536 or any((data, bss, entry, relocs)) or package[start:start + 8] != b"\0asm\1\0\0\0":
                raise ValueError("Invalid Arclet package: WASM segment")
        else:
            if code % 4 or entry >= code or abi not in (None, (major, minor)):
                raise ValueError("Invalid Arclet package: native ABI or entry")
            abi = major, minor
        architectures.append(ARCH[arch])
    if abi is None:
        raise ValueError("Invalid Arclet package: missing native segment")

    info = None
    if package[end:end + 4] == b"ACMP":
        if kind:
            raise ValueError("Build compatibility is for ordinary game packages")
        if end + ACMP_SIZE > len(package):
            raise ValueError("Truncated build compatibility record; rebuild with a current Arclet SDK")
        fields = package[end:end + ACMP_FIELDS.size]
        _, schema, size, *data = ACMP_FIELDS.unpack(fields)
        if schema != SCHEMA or size != ACMP_SIZE:
            raise ValueError("Unsupported build compatibility schema or size; rebuild with a supported Arclet SDK")
        actual = package[end + ACMP_FIELDS.size:end + ACMP_SIZE]
        if not hmac.compare_digest(actual, digest(memoryview(package)[:end], fields)):
            raise ValueError("Build compatibility digest mismatch; upload the unchanged .arc build")
        sdk, minimum, floor, flags = data[:3], data[3:6], data[6:9], data[9]
        check_version(sdk, "SDK version", 65535)
        check_version(minimum, "minimum OS", 255)
        check_version(floor, "automatic OS floor", 255)
        if minimum < floor or flags != int(minimum > floor):
            raise ValueError("Invalid minimum OS or override in build compatibility record")
        api, modes, axes_req, axes_used, buttons_req, buttons_used, feats_req, feats_used, ram, wanted = \
            struct.unpack_from("<4B6I", package, manifest + 12)
        if (api not in (1, 2) or not 1 <= modes <= 3 or axes_req not in (0, 2, 4)
                or axes_used not in (0, 2, 4) or axes_req > axes_used
                or buttons_req & ~buttons_used or buttons_used & ~0xffff
                or feats_req & ~feats_used or feats_used & ~((1 << len(FEATURES)) - 1) or ram > wanted):
            raise ValueError("Invalid build capabilities: check display, buttons, axes, features, and RAM in game.json")
        info = {
            "schema": schema, "sdk": text(sdk), "min_system": text(minimum), "os_floor": text(floor),
            "min_system_override": bool(flags), "abi": text(abi), "arch": [a for a in architectures if a != "wasm"],
            "wasm": "wasm" in architectures, "api": "arduboy" if api == 2 else "native",
            "display": named(modes, {"mono": 1, "color": 2}),
            "requires": {"axes": axes_req, "buttons": named(buttons_req, BUTTONS), "features": named(feats_req, FEATURES)},
            "uses": {"axes": axes_used, "buttons": named(buttons_used & ~buttons_req, BUTTONS),
                     "features": named(feats_used & ~feats_req, FEATURES)},
            "ram": ram, "ram_wanted": wanted,
        }
        end += ACMP_SIZE
    elif required:
        raise ValueError("Missing build compatibility: rebuild with a current Arclet SDK for OS, SDK and capabilities")
    tail = package[end:]
    signed = (len(tail) == 72 and tail[:4] == b"ARSG"
              or len(tail) == 200 and tail[:4] == b"ARCC" and tail[128:132] == b"ARSG")
    if not signed and (tail or required):
        raise ValueError("Missing or invalid Arclet signing envelope; rebuild and upload the original .arc")
    return Package(end, info)


def inspect(path, *, required=False):
    return parse(Path(path).read_bytes(), required=required, allow_system=not required).compatibility


def summary(info):
    if not info:
        return "Compatibility unavailable: legacy .arc does not record minimum Arclet OS or SDK"
    minimum = f"Arclet OS ≥{info['min_system']}"
    if info["min_system_override"]:
        minimum += f" (declared; verified floor {info['os_floor']})"
    def group(label, values):
        buttons, features = ", ".join(values["buttons"]) or "none", ", ".join(values["features"]) or "none"
        return f"  {label}: buttons {buttons}; features {features}; analog axes {values['axes']}"
    uses = dict(info["uses"])
    if uses["axes"] <= info["requires"]["axes"]:
        uses["axes"] = 0
    arch = ", ".join(info["arch"])
    if info["wasm"]:
        arch += " + WASM"
    return "\n".join((f"{minimum} · SDK {info['sdk']} · ABI {info['abi']} · {info['api']}, {arch}",
                      f"  Display: {' / '.join(info['display'])}; game heap {info['ram']} B minimum, {info['ram_wanted']} B target",
                      group("Required", info["requires"]), group("Optional", uses)))

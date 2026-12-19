"""Arclet ABI 1.0 package requirements and the one admission rule.

The same rule runs in the firmware (Arclet os/kernel/loader/fit.h), the Store, Studio
Core, the CLI and Arclet Network; the fixtures in sdk/tests/admission/ hold them to it.
See Arclet os/abi-1.0.md. Parsing binds a report to the package bytes; it is not a
signature trust check.
"""
from dataclasses import dataclass
import re
import struct

HEADER = struct.Struct("<IHHIIIII")
SEGMENT = struct.Struct("<B3xHHIIIIII")
MANIFEST_HEAD = struct.Struct("<IHHII3H3B3BBBHHBBBBHHBBIIIIIHHI")  # ArcManifest up to interfaces[]
MANIFEST_TAIL = struct.Struct("<28s32s48s32s64s")                      # id .. net_hosts
ARC_MAGIC, MANIFEST_MAGIC, CERT_MAGIC, SIG_MAGIC = 0x304C4341, 0x4D435241, 0x43435241, 0x47535241
FORMAT = 1
ABI = (1, 0)
MAX_INTERFACES = 20
REQUIRED = 0x8000

KINDS = {0: "game", 1: "system", 2: "driver"}
ARCH = {1: "esp32", 2: "esp32s3", 3: "riscv32", 128: "wasm"}
ARCH_ID = {name: arch for arch, name in ARCH.items()}
INTERFACES = {"core": 1, "display": 2, "gfx": 3, "text": 4, "input": 5, "audio": 6, "saves": 7, "memory": 8,
              "resources": 9, "net": 10, "local": 11, "online": 12, "database": 13, "files": 14,
              "achievements": 15, "r3d": 16, "system": 64}
INTERFACE_NAME = {v: k for k, v in INTERFACES.items()}
PANELS = {"mono": 1, "color": 2}
FORMATS = {"index4": 1, "index8": 2}
ACTIONS = {"confirm": 1, "back": 2, "move": 4}
BUTTONS = dict(zip(("up", "down", "left", "right", "a", "b", "x", "y", "l1", "r1", "l2", "r2",
                    "start", "select", "l3", "r3"), (1 << n for n in range(16))))
DPAD = 15
HARDWARE = {"color-display": 1, "mono-display": 2, "psram": 4, "sd": 8, "speaker": 16, "piezo": 32,
            "wifi": 64, "gamepad": 128}
PERMITS = {"net": 1, "cloud-database": 2, "cloud-files": 4}
POINTER = {0: "none", 1: "uses", 2: "needs"}
SEMVER = re.compile(r"(?:0|[1-9][0-9]{0,4})\.(?:0|[1-9][0-9]{0,4})\.(?:0|[1-9][0-9]{0,4})\Z")

# Every admission refusal, in the order the rule checks. The text is what a player
# or developer reads; {name} and friends are filled from the details.
REASONS = {
    "format": "built for a pre-release Arclet ABI or not an Arclet package; rebuild it with SDK 0.2 or newer",
    "abi": "needs Arclet ABI {need}; this system runs ABI {have}",
    "isa": "has no code for this chip ({arch})",
    "abi_minor": "needs Arclet ABI {need}; this system runs ABI {have}",
    "os": "needs Arclet OS {need} or newer",
    "interface": "needs the {name} interface, which this system does not have",
    "interface_version": "needs {name} {need}; this system has {have}",
    "panel": "does not run on a {panel} screen",
    "canvas": "needs a screen of at least {w} x {h}",
    "input": "needs {name}",
    "hardware": "needs {name}",
}
ORDER = tuple(REASONS)


def version(text, field, limit=255):
    if not isinstance(text, str) or not SEMVER.fullmatch(text):
        raise ValueError(f"{field} must be an exact version, e.g. 0.2.0")
    parts = tuple(map(int, text.split(".")))
    if not any(parts) or max(parts) > limit:
        raise ValueError(f"{field} must be nonzero with version components at most {limit}")
    return parts


def text(parts):
    return ".".join(map(str, parts))


def iface_version(text_):
    """'1.0' -> (1, 0)"""
    if not isinstance(text_, str) or not re.fullmatch(r"[1-9][0-9]{0,2}\.(?:0|[1-9][0-9]{0,2})", text_):
        raise ValueError(f"interface version must be MAJOR.MINOR, e.g. 1.0, not {text_!r}")
    major, minor = map(int, text_.split("."))
    if major > 255 or minor > 255:
        raise ValueError(f"interface version {text_} is out of range")
    return major, minor


def named(mask, choices):
    return [name for name, bit in choices.items() if mask & bit]


def bits(names, choices, what):
    value = 0
    for name in names:
        if name not in choices:
            raise ValueError(f"unknown {what} {name!r} (one of {', '.join(choices)})")
        value |= choices[name]
    return value


def cstr(raw, field):
    if b"\0" not in raw:
        raise ValueError(f"Invalid Arclet package: {field} is not terminated")
    try:
        return raw[:raw.index(b"\0")].decode()
    except UnicodeDecodeError:
        raise ValueError(f"Invalid Arclet package: {field} is not UTF-8") from None


MANIFEST_SIZE = MANIFEST_HEAD.size + 4 * MAX_INTERFACES + MANIFEST_TAIL.size


def pack_manifest(m):
    """The signed manifest bytes for a dict shaped like parse_manifest()'s result."""
    reqs = sorted(m["interfaces"].items(), key=lambda kv: INTERFACES[kv[0]])
    if len(reqs) > MAX_INTERFACES:
        raise ValueError(f"at most {MAX_INTERFACES} interfaces")
    table = b"".join(struct.pack("<HH", INTERFACES[name] | (REQUIRED if req else 0), major << 8 | minor)
                     for name, ((major, minor), req) in reqs).ljust(MAX_INTERFACES * 4, b"\0")
    gv = m["version"]

    def field(value, size):
        raw = value.encode()
        if len(raw) >= size:
            raise ValueError(f"{value!r} is longer than {size - 1} bytes in UTF-8")
        return raw

    head = MANIFEST_HEAD.pack(
        MANIFEST_MAGIC, FORMAT, MANIFEST_SIZE, gv[0] << 16 | gv[1] << 8 | gv[2],
        {v: k for k, v in KINDS.items()}[m["kind"]], *m["sdk"], *m["min_os"], *m["os_floor"],
        bits(m["panels"], PANELS, "panel"), bits(m["canvas"]["formats"], FORMATS, "canvas format"),
        *m["canvas"]["min"],
        bits(m["requires"]["actions"], ACTIONS, "action"), bits(m["uses"]["actions"], ACTIONS, "action"),
        m["requires"]["axes"], m["uses"]["axes"],
        bits(m["requires"]["buttons"], BUTTONS, "button"), bits(m["uses"]["buttons"], BUTTONS, "button"),
        {v: k for k, v in POINTER.items()}[m["pointer"]], len(reqs),
        bits(m["requires"]["hardware"], HARDWARE, "hardware"), bits(m["uses"]["hardware"], HARDWARE, "hardware"),
        bits(m["permissions"], PERMITS, "permission"), m["ram"], m["ram_wanted"], *m["preview"])
    tail = MANIFEST_TAIL.pack(field(m["id"], 28), field(m["title_en"], 32), field(m["title_uk"], 48),
                              field(m["author"], 32), field(",".join(m["net_hosts"]), 64))
    return head + table + tail


def parse_manifest(raw):
    if len(raw) != MANIFEST_SIZE:
        raise ValueError("Invalid Arclet package: manifest size")
    (magic, fmt, size, gv, kind, s0, s1, s2, o0, o1, o2, f0, f1, f2, panels, formats, cw, ch,
     act_req, act_use, ax_req, ax_use, btn_req, btn_use, pointer, count, hw_req, hw_use, permits,
     ram, wanted, pw, ph, poff) = MANIFEST_HEAD.unpack_from(raw)
    ident, en, uk, author, hosts = MANIFEST_TAIL.unpack_from(raw, MANIFEST_HEAD.size + 4 * MAX_INTERFACES)
    if magic != MANIFEST_MAGIC or fmt != FORMAT or size != MANIFEST_SIZE:
        raise ValueError(REASONS["format"])
    if kind not in KINDS:
        raise ValueError("Invalid Arclet package: unknown kind")
    if count > MAX_INTERFACES:
        raise ValueError("Invalid Arclet package: interface list")
    interfaces = {}
    for i in range(MAX_INTERFACES):
        ident_, ver = struct.unpack_from("<HH", raw, MANIFEST_HEAD.size + i * 4)
        if i >= count:
            if ident_ or ver:
                raise ValueError("Invalid Arclet package: interface table padding")
            continue
        iid = ident_ & ~REQUIRED
        if iid not in INTERFACE_NAME or INTERFACE_NAME[iid] in interfaces or ver >> 8 == 0:
            raise ValueError("Invalid Arclet package: interface list")
        if iid == INTERFACES["system"] and kind == 0:
            raise ValueError("Invalid Arclet package: a game cannot list the system interface")
        interfaces[INTERFACE_NAME[iid]] = ((ver >> 8, ver & 0xff), bool(ident_ & REQUIRED))
    sdk, min_os, floor = (s0, s1, s2), (o0, o1, o2), (f0, f1, f2)
    if (not any(sdk) or not any(min_os) or min_os < floor or not panels or panels & ~3 or not formats or formats & ~3
            or act_req & ~act_use or act_use & ~7 or ax_req > ax_use or ax_req not in (0, 2, 4)
            or ax_use not in (0, 2, 4) or btn_req & ~btn_use or pointer > 2 or hw_req & ~hw_use
            or permits & ~7 or ram > wanted or not cw or not ch):
        raise ValueError("Invalid Arclet package: requirements in the manifest")
    return {
        "kind": KINDS[kind], "version": (gv >> 16, gv >> 8 & 0xff, gv & 0xff), "sdk": sdk, "min_os": min_os,
        "os_floor": floor, "panels": named(panels, PANELS),
        "canvas": {"min": (cw, ch), "formats": named(formats, FORMATS)},
        "requires": {"actions": named(act_req, ACTIONS), "buttons": named(btn_req, BUTTONS), "axes": ax_req,
                     "hardware": named(hw_req, HARDWARE)},
        "uses": {"actions": named(act_use, ACTIONS), "buttons": named(btn_use, BUTTONS), "axes": ax_use,
                 "hardware": named(hw_use, HARDWARE)},
        "pointer": POINTER[pointer], "interfaces": interfaces, "permissions": named(permits, PERMITS),
        "ram": ram, "ram_wanted": wanted, "preview": (pw, ph, poff),
        "id": cstr(ident, "id"), "title_en": cstr(en, "title"), "title_uk": cstr(uk, "title"),
        "author": cstr(author, "author"), "net_hosts": [h for h in cstr(hosts, "net hosts").split(",") if h],
    }


@dataclass(frozen=True)
class Package:
    body_end: int   # excludes the signing envelope
    manifest: dict
    segments: list  # [{"arch": "esp32", "abi": (1, 0)}]
    signed: bool

    def info(self):
        """The record the CLI, the Store and Studio print and decide by."""
        m = self.manifest
        native = [s for s in self.segments if s["arch"] != "wasm"]
        abi = min((s["abi"] for s in native), default=ABI)
        return {**m, "abi": abi, "arch": [s["arch"] for s in native],
                "segments": self.segments, "wasm": any(s["arch"] == "wasm" for s in self.segments)}


def parse(package, *, signed=False):
    """Validate an .arc of format 1. A pre-release package raises the `format` reason."""
    if len(package) < HEADER.size:
        raise ValueError(REASONS["format"])
    magic, fmt, hsize, moff, msize, table, count, _ = HEADER.unpack_from(package)
    if magic != ARC_MAGIC or fmt != FORMAT:
        raise ValueError(REASONS["format"])
    if (hsize, moff, msize, table) != (HEADER.size, HEADER.size, MANIFEST_SIZE, HEADER.size + MANIFEST_SIZE) \
            or not 1 <= count <= 4 or table + count * SEGMENT.size > len(package):
        raise ValueError("Invalid Arclet package: header")
    manifest = parse_manifest(package[moff:moff + msize])
    end = table + count * SEGMENT.size
    segments = []
    for i in range(count):
        arch, major, minor, start, code, data, bss, entry, relocs = SEGMENT.unpack_from(package, table + i * SEGMENT.size)
        if arch not in ARCH or any(s["arch"] == ARCH[arch] for s in segments) or start != end or not code:
            raise ValueError("Invalid Arclet package: segment architecture or range")
        end = (start + code + data + 4 * relocs + 3) & ~3
        if end > len(package):
            raise ValueError("Invalid Arclet package: truncated segment")
        if arch == 128:
            if not 8 <= code <= 65536 or any((data, bss, entry, relocs)) or package[start:start + 8] != b"\0asm\1\0\0\0":
                raise ValueError("Invalid Arclet package: WASM segment")
        elif code % 4 or entry >= code:
            raise ValueError("Invalid Arclet package: native entry")
        segments.append({"arch": ARCH[arch], "abi": (major, minor)})
    if not any(s["arch"] != "wasm" for s in segments):
        raise ValueError("Invalid Arclet package: missing native segment")
    tail = package[end:]
    has_sig = (len(tail) == 72 and tail[:4] == b"ARSG"
               or len(tail) == 200 and tail[:4] == b"ARCC" and tail[128:132] == b"ARSG")
    if not has_sig and (tail or signed):
        raise ValueError("Missing or invalid Arclet signing envelope; rebuild and upload the original .arc")
    return Package(end, manifest, segments, has_sig)


def inspect(path, *, signed=False):
    from pathlib import Path
    return parse(Path(path).read_bytes(), signed=signed).info()


# ---------------- the floor ----------------

def os_floor(interfaces, policy):
    """The newest 'first OS' over the required interfaces (policy: sdk/compatibility.json)."""
    floor = version(policy["base"], "base OS")
    for name, ((major, minor), required) in interfaces.items():
        if not required:
            continue
        table = policy["interfaces"].get(name, {})
        known = [iface_version(v) for v in table]
        exact = f"{major}.{minor}"
        if exact in table:
            first = table[exact]
        else:
            newer = [v for v in known if v[0] == major and v[1] >= minor]
            if not newer:
                raise ValueError(f"no Arclet OS is known to have {name} {exact}; use a supported SDK")
            first = table[text(min(newer))]
        floor = max(floor, version(first, f"first OS of {name} {exact}"))
    return floor


# ---------------- admission ----------------

def console_profile(raw):
    """Normalise a console profile (sdk/tests/admission/consoles.json shape)."""
    p = dict(raw)
    p["os"] = version(p["os"], "console OS")
    p["abi"] = tuple(p["abi"])
    p["interfaces"] = {k: iface_version(v) for k, v in p["interfaces"].items()}
    return p


def admit(info, console):
    """None when the package may start on the console, else (code, details)."""
    c = console if isinstance(console["os"], tuple) else console_profile(console)
    if info.get("format", FORMAT) != FORMAT:
        return "format", {}
    native = [s for s in info["segments"] if s["arch"] != "wasm"]
    if not any(s["abi"][0] == c["abi"][0] for s in native):
        need = min(s["abi"] for s in native)
        return "abi", {"need": text(need), "have": text(c["abi"])}
    seg = next((s for s in native if s["arch"] == c["arch"]), None)
    if seg is None:
        return "isa", {"arch": c["arch"]}
    if seg["abi"][0] != c["abi"][0] or seg["abi"][1] > c["abi"][1]:
        return "abi_minor", {"need": text(seg["abi"]), "have": text(c["abi"])}
    if tuple(info["min_os"]) > c["os"]:
        return "os", {"need": text(info["min_os"])}
    for name, ((major, minor), required) in sorted(info["interfaces"].items(), key=lambda kv: INTERFACES[kv[0]]):
        if not required:
            continue
        have = c["interfaces"].get(name)
        if have is None:
            return "interface", {"name": name}
        if have[0] != major or have[1] < minor:
            return "interface_version", {"name": name, "need": f"{major}.{minor}", "have": text(have)}
    if c["panel"] not in info["panels"]:
        return "panel", {"panel": c["panel"]}
    w, h = info["canvas"]["min"]
    if w > c["width"] or h > c["height"] or not set(info["canvas"]["formats"]) & set(c["formats"]):
        return "canvas", {"w": w, "h": h}
    buttons = set(c["buttons"])
    have_actions = {"confirm": "a" in buttons or c["pointer"], "back": "b" in buttons,
                    "move": {"up", "down", "left", "right"} <= buttons or c["axes"] >= 2 or c["pointer"]}
    for action in info["requires"]["actions"]:
        if not have_actions[action]:
            return "input", {"name": f"the {action} action"}
    missing = [b for b in info["requires"]["buttons"] if b not in buttons]
    if missing:
        return "input", {"name": "the " + ", ".join(missing) + " button" + ("s" if len(missing) > 1 else "")}
    if info["requires"]["axes"] > c["axes"]:
        return "input", {"name": f"{info['requires']['axes']} analog axes"}
    if info["pointer"] == "needs" and not c["pointer"]:
        return "input", {"name": "a touch screen or other pointer"}
    lacking = [hw for hw in info["requires"]["hardware"] if hw not in c["hardware"]]
    if lacking:
        return "hardware", {"name": ", ".join(lacking)}
    return None


def reason(result):
    if result is None:
        return "fits"
    code, details = result
    return REASONS[code].format(**details)


def summary(info):
    def need(group):
        g = info[group]
        parts = [", ".join(g["actions"]) or "no actions"]
        if g["buttons"]:
            parts.append("buttons " + ", ".join(g["buttons"]))
        if g["axes"]:
            parts.append(f"{g['axes']} axes")
        if g["hardware"]:
            parts.append("hardware " + ", ".join(g["hardware"]))
        return "; ".join(parts)

    req = [f"{n} {text(v)}" for n, (v, r) in info["interfaces"].items() if r]
    opt = [f"{n} {text(v)}" for n, (v, r) in info["interfaces"].items() if not r]
    minimum = f"Arclet OS ≥{text(info['min_os'])}"
    if tuple(info["min_os"]) > tuple(info["os_floor"]):
        minimum += f" (declared; floor {text(info['os_floor'])})"
    arch = ", ".join(info["arch"]) + (" + WASM" if info["wasm"] else "")
    w, h = info["canvas"]["min"]
    return "\n".join((
        f"{minimum} · ABI {text(info['abi'])} · {arch} · built with SDK {text(info['sdk'])}",
        f"  Screen: {' / '.join(info['panels'])}, canvas ≥{w}x{h} ({', '.join(info['canvas']['formats'])})"
        f"; pointer {info['pointer']}; heap {info['ram']} B minimum, {info['ram_wanted']} B target",
        f"  Interfaces required: {', '.join(req) or 'none'}; optional: {', '.join(opt) or 'none'}",
        f"  Input required: {need('requires')}",
        f"  Permissions: {', '.join(info['permissions']) or 'none'}"))

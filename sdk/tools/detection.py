"""Local linked-code evidence, never authority to grant access or require hardware."""
from arclet_compat import BUTTONS, named

# Observed SDK calls are hints only: they never grant a permission or require hardware.
OBSERVED = {"dynamic", "networkStatus", "local", "match", "sessions", "achievement", "services", "cloud_database",
            "cloud_files", "matchmaking", "runtime_instances"}


def linked_usage(symbols, text_index):
    """Read only retained SDK marker labels. No source scanning or instruction guessing."""
    used, mask = set(), 0
    for name, _, section in symbols:
        if section != text_index or not name.startswith("__arclet_v1_"):
            continue
        tag, _, serial = name.removeprefix("__arclet_v1_").rpartition("_")
        if not serial.isdecimal():
            continue
        if tag in OBSERVED:
            used.add(tag)
        elif tag.startswith("buttons_"):
            value = tag.removeprefix("buttons_")
            if 1 <= len(value) <= 5 and value.isdecimal() and int(value) <= 0xffff:
                mask |= int(value)
    return used, mask


def with_usage(meta, by_target):
    """Add the buttons the linked code reads to uses.buttons. The source manifest stays untouched."""
    from compatibility import requirements
    requirements(meta)  # never normalize away invalid declarations
    optional = dict(meta.get("uses", {}))
    buttons = 0
    for _, mask in by_target.values():
        buttons |= mask
    optional["buttons"] = optional.get("buttons", []) + named(buttons & ~0x3f, BUTTONS)
    return {**meta, "uses": optional}


def server_exports(wasm):
    """Read known function names only from the WASM v1 export section (not arbitrary strings).
    Advisory: no signature/type validation, no execution, no inference of service permission.
    """
    from io import BytesIO

    def uint(stream):
        result = 0
        for shift in range(0, 35, 7):
            byte = stream.read(1)[0]
            result |= (byte & 127) << shift
            if byte < 128 and result <= 0xffffffff:
                return result
        raise ValueError

    known = {b"arc_event", b"arc_buffer", b"arc_cloud_rpc", b"arc_init", b"arc_accept"}
    stream = BytesIO(wasm[8:])
    try:
        while section := stream.read(1):
            size = uint(stream)
            payload = stream.read(size)
            if len(payload) != size:
                return None
            if section != b"\x07":
                continue
            table = BytesIO(payload)
            exports = set()
            for _ in range(uint(table)):
                name = table.read(uint(table))
                kind = table.read(1)
                uint(table)  # index
                if kind == b"\0" and name in known:
                    exports.add(name.decode())
            return exports if not table.read(1) else None
        return set()
    except (IndexError, ValueError):
        return None


def report(meta, by_target, info, layout, wasm):
    """Describe provenance at build time; arclet inspect reads the signed manifest."""
    from arclet_compat import summary
    from services import inferred, flags

    def names(values):
        return ", ".join(sorted(values)) or "none"

    for target, (calls, mask) in by_target.items():
        labels = (calls - {"dynamic"}) | set(named(mask, BUTTONS))
        print(f"  Linked SDK calls ({target}, {layout}): {names(labels)}")
    calls = set().union(*(entry[0] for entry in by_target.values()))
    if "dynamic" in calls:
        print("  Dynamic button mask: declare additional buttons in game.json.")
    listed = set(info["interfaces"])
    access = {"local": "local", "match": "online", "sessions": "online", "cloud_database": "database",
              "cloud_files": "files"}
    missing = {call for call, iface in access.items() if call in calls and iface not in listed}
    if "networkStatus" in calls and "net" not in listed:
        print("  Network status checked; this does not authorize net or add hosts.")
    if missing:
        print(f"  Check game.json for {names(missing)}: the calls are linked, the interface is not listed.")
    if wasm is not None:
        exports = server_exports(wasm)
        print(f"  Server module: {len(wasm)} B, not part of the package; exports: " + ("unknown" if exports is None else names(exports)))
    defaults, overrides = inferred(meta), flags(meta.get("services", {}))
    if defaults or overrides:
        enabled = [key for key, on in {**defaults, **overrides}.items() if on]
        print(f"  SDK service flags: {names(enabled)}; explicit overrides: {names(overrides)} (not permissions)")
    for line in summary(info).splitlines():
        print("  " + line.strip())

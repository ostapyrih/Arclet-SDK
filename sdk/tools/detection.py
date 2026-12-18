"""Local linked-code evidence, never authority to grant access or require hardware."""
from arclet_compat import BUTTONS, named

# Other observed SDK calls are hints only. In particular, even optional network,
# match and local bits affect the OS permission / session paths.
OPTIONAL = {"audio", "rumble"}
OBSERVED = OPTIONAL | {"dynamic", "networkStatus", "local", "match", "sessions", "achievement", "services", "cloud_database", "cloud_files", "matchmaking", "runtime_instances"}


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
    """Union just this package's targets. The source manifest stays untouched."""
    from compatibility import capabilities
    capabilities(meta, meta.get("type") == "arduboy")  # never normalize away invalid declarations
    optional = dict(meta.get("uses", {}))
    buttons = 0
    features = set()
    for calls, mask in by_target.values():
        buttons |= mask
        features.update(calls & OPTIONAL)
    optional["buttons"] = optional.get("buttons", []) + named(buttons, BUTTONS)
    optional["features"] = optional.get("features", []) + sorted(features)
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

    known = {b"arc_event", b"arc_buffer", b"arc_world", b"arc_record", b"arc_init", b"arc_accept"}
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
    """Describe provenance at build time; arclet inspect reads the actual signed masks."""
    from services import inferred, flags

    def names(values):
        return ", ".join(sorted(values)) or "none"

    for target, (calls, mask) in by_target.items():
        labels = (calls - {"dynamic"}) | set(named(mask, BUTTONS))
        print(f"  Linked SDK calls ({target}, {layout}): {names(labels)}")
    calls = set().union(*(entry[0] for entry in by_target.values()))
    manual = meta.get("uses", {})
    declared_buttons = set(manual.get("buttons", []))
    if "core" in declared_buttons:
        declared_buttons.update(("dpad", "a", "b"))
    if "dpad" in declared_buttons:
        declared_buttons.update(("up", "down", "left", "right"))
    added_buttons = set(info["uses"]["buttons"]) - declared_buttons
    added_features = (set(info["uses"]["features"]) & OPTIONAL) - set(manual.get("features", []))
    if added_buttons or added_features:
        print(f"  Auto-added optional: {names(added_buttons | added_features)}")
    if "dynamic" in calls:
        print("  Dynamic button mask: declare additional buttons in game.json.")
    declared = set(info["requires"]["features"] + info["uses"]["features"])
    access = (calls & {"local", "match", "sessions"}) - declared
    if "world" in meta:
        access.discard("sessions")  # world clients also use the Sessions helper
    if "networkStatus" in calls and "net" not in declared:
        print("  Network status checked; this does not authorize net or add hosts.")
    if access:
        print(f"  Check game.json policy for {names(access)}; no permissions inferred.")
    if wasm is not None:
        exports = server_exports(wasm)
        print("  WASM function exports: " + ("unknown" if exports is None else names(exports)))
    if "sessions" in meta or "world" in meta or wasm is not None:
        policies = [name for name in ("server", "sessions", "world") if name in meta]
        print(f"  Derived policy: {names(policies)} (game.json + segments)")
    defaults, overrides = inferred(meta), flags(meta.get("services", {}))
    if defaults or overrides:
        enabled = [key for key, on in {**defaults, **overrides}.items() if on]
        print(f"  SDK service flags: {names(enabled)}; explicit overrides: {names(overrides)} (not permissions)")
    sources = [key + ": " + ("game.json" if key in meta else "default")
               for key in ("display", "requires", "ram", "ram_wanted")]
    print("  " + "; ".join(sources) + ". Direct SystemApi usage is not inferred.")

def linked_session_control(by_target):
    """These calls share Sessions permissions, but require newer firmware."""
    calls = set().union(*(entry[0] for entry in by_target.values()))
    return bool(calls & {"matchmaking", "runtime_instances"})

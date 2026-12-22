"""Turn game.json into the signed requirements of an ABI 1.0 package.

The developer names features, buttons and hardware; the package lists interfaces with
versions, actions, buttons, hardware and permissions. The OS floor comes from the
interfaces the game requires (arclet_compat.os_floor over sdk/compatibility.json), never
from the SDK version: a newer SDK with the same calls gives the same floor.
"""
import hashlib
import json
from pathlib import Path

from arclet_compat import (ACTIONS, BUTTONS, FORMATS, HARDWARE, INTERFACES, PANELS, iface_version, os_floor,
                           text, version)

# Every 1.0 OS has these on every board; a call with nothing to do (a tone without a
# speaker) does nothing. A game always lists them as required.
BASE = ("core", "display", "gfx", "text", "input", "audio", "saves", "memory", "resources", "achievements")
# The version a game is built for: the headers of this SDK, 1.0 when not listed.
CURRENT = {"audio": (1, 1), "online": (1, 1)}
# game.json features and what they become in the package.
FEATURES = {
    "audio": {}, "rumble": {},
    "net": {"interface": "net", "permit": "net"},
    "sd": {"hardware": "sd"},
    "local": {"interface": "local"},
    "match": {"interface": "online"},
    "server": {"interface": "online"},
    "sessions": {"interface": "online"},
    "cloud-database": {"interface": "database", "permit": "cloud-database"},
    "cloud-files": {"interface": "files", "permit": "cloud-files"},
    "3d": {"interface": "r3d"},
}
GROUP_KEYS = {"buttons", "actions", "features", "axes", "pointer", "hardware"}


def _list(entry, key, group):
    value = entry.get(key, [])
    if not isinstance(value, list) or any(not isinstance(v, str) for v in value):
        raise ValueError(f"{group}.{key} must be a list of names in game.json")
    return value


def _group(meta, group, arduboy):
    default = {"buttons": ["core"]} if group == "requires" else {}
    entry = meta.get(group, default)
    if not isinstance(entry, dict) or set(entry) - GROUP_KEYS:
        raise ValueError(f"{group} may contain only {', '.join(sorted(GROUP_KEYS))} in game.json")
    axes = entry.get("axes", 0)
    if type(axes) is not int or axes not in (0, 2, 4):
        raise ValueError(f"{group}.axes must be 0, 2 or 4 in game.json")
    pointer = entry.get("pointer", False)
    if type(pointer) is not bool:
        raise ValueError(f"{group}.pointer must be true or false in game.json")
    actions, buttons = set(_list(entry, "actions", group)), set()
    for name in _list(entry, "buttons", group):
        if name == "core":
            actions |= {"confirm", "back", "move"}
        elif name == "dpad":
            actions.add("move")
        elif name == "a":
            actions.add("confirm")
        elif name == "b":
            actions.add("back")
        elif name in ("up", "down", "left", "right"):
            actions.add("move")
        elif name in BUTTONS:
            buttons.add(name)
        else:
            raise ValueError(f"{group}.buttons contains an unknown button {name!r} in game.json")
    if actions - ACTIONS.keys():
        raise ValueError(f"{group}.actions must name confirm, back or move in game.json")
    features = _list(entry, "features", group)
    for f in features:
        if f not in FEATURES or f in ("sessions", "server"):
            raise ValueError(f"{group}.features contains an unknown feature {f!r} in game.json")
    hardware = set(_list(entry, "hardware", group))
    if hardware - HARDWARE.keys():
        raise ValueError(f"{group}.hardware names unknown hardware in game.json (one of {', '.join(HARDWARE)})")
    return {"actions": actions, "buttons": buttons, "axes": axes, "pointer": pointer,
            "features": set(features), "hardware": hardware}


def requirements(meta):
    """The package requirements game.json asks for (no OS versions yet)."""
    if "world" in meta:
        raise ValueError("Worlds is retired; use sessions and Cloud Database")
    arduboy = meta.get("type", "native") == "arduboy"
    if meta.get("type", "native") not in ("native", "arduboy"):
        raise ValueError('type must be "native" or "arduboy" in game.json')
    panels = meta.get("display", ["mono"] if arduboy else ["mono", "color"])
    if not isinstance(panels, list) or not panels or set(panels) - PANELS.keys():
        raise ValueError("display must list mono and/or color in game.json")
    canvas = meta.get("canvas", {})
    if not isinstance(canvas, dict) or set(canvas) - {"min", "formats"}:
        raise ValueError("canvas may contain only min and formats in game.json")
    small = (128, 64) if "mono" in panels else (160, 120)
    size = canvas.get("min", list(small))
    if (not isinstance(size, list) or len(size) != 2 or any(type(v) is not int or not 1 <= v <= 1024 for v in size)):
        raise ValueError("canvas.min must be [width, height] in pixels in game.json")
    formats = canvas.get("formats", list(FORMATS))
    if not isinstance(formats, list) or not formats or set(formats) - FORMATS.keys():
        raise ValueError("canvas.formats must list index4 and/or index8 in game.json")
    req, use = _group(meta, "requires", arduboy), _group(meta, "uses", arduboy)
    if meta.get("server"):
        use["features"].add("server")
    if "sessions" in meta:
        req["features"].add("sessions")
    for key in ("actions", "buttons", "features", "hardware"):
        use[key] |= req[key]
    use["axes"] = max(use["axes"], req["axes"])
    interfaces = {name: (CURRENT.get(name, (1, 0)), True) for name in BASE}
    permits, hw_req, hw_use = set(), set(req["hardware"]), set(use["hardware"])
    for group, required in ((use, False), (req, True)):
        for f in group["features"]:
            effect = FEATURES[f]
            if "interface" in effect:
                name = effect["interface"]
                interfaces[name] = (CURRENT.get(name, (1, 0)), required or interfaces.get(name, (None, False))[1])
            if "permit" in effect:
                permits.add(effect["permit"])
            if "hardware" in effect:
                (hw_req if required else hw_use).add(effect["hardware"])
    hw_use |= hw_req
    for name, spec in meta.get("interfaces", {}).items():
        # Explicit versions, for a game that needs a newer minor than 1.0.
        if name not in INTERFACES or name == "system" or not isinstance(spec, str):
            raise ValueError(f"interfaces.{name} must be a known interface with a version in game.json")
        if name not in interfaces:
            raise ValueError(f"interfaces.{name}: list the feature that uses it under requires or uses")
        interfaces[name] = (iface_version(spec), interfaces[name][1])
    hosts = meta.get("net", {}).get("hosts", [])
    if hosts and "net" not in permits:
        raise ValueError('game.json lists "net" hosts but not the "net" feature (requires or uses)')
    heap = meta.get("ram", 0)
    target = meta.get("ram_wanted", heap)
    if type(heap) is not int or type(target) is not int or not 0 <= heap <= target <= 0xffffffff:
        raise ValueError("ram and ram_wanted must be non-negative bytes with ram_wanted >= ram in game.json")
    pointer = "needs" if req["pointer"] else "uses" if use["pointer"] else "none"
    return {
        "panels": [p for p in PANELS if p in panels],
        "canvas": {"min": tuple(size), "formats": [f for f in FORMATS if f in formats]},
        "requires": {"actions": [a for a in ACTIONS if a in req["actions"]],
                     "buttons": [b for b in BUTTONS if b in req["buttons"]], "axes": req["axes"],
                     "hardware": [h for h in HARDWARE if h in hw_req]},
        "uses": {"actions": [a for a in ACTIONS if a in use["actions"]],
                 "buttons": [b for b in BUTTONS if b in use["buttons"]], "axes": use["axes"],
                 "hardware": [h for h in HARDWARE if h in hw_use]},
        "pointer": pointer, "interfaces": interfaces, "permissions": sorted(permits),
        "ram": heap, "ram_wanted": target, "net_hosts": list(hosts),
    }


def policy(root):
    root = Path(root)
    data = json.loads((root / "sdk/compatibility.json").read_bytes())
    if data.get("schema") != 2:
        raise ValueError("sdk/compatibility.json is not the ABI 1.0 policy; use a supported SDK")
    for path, expected in data["surface"].items():
        if hashlib.sha256((root / path).read_bytes()).hexdigest() != expected:
            raise ValueError(f"No verified first-OS table for changed SDK header {path}; use a supported SDK")
    return data


def resolve(root, meta, abi):
    """(sdk, min_os, floor, requirements) for a game built with the SDK at root."""
    root = Path(root)
    sdk = version(json.loads((root / "sdk.json").read_bytes()).get("version"), "Pinned SDK version", 65535)
    if meta.get("sdk") != text(sdk):
        raise ValueError(f"game.json must pin the exact SDK used to build: {text(sdk)}")
    rules = policy(root)
    if rules["abi"] != text(abi):
        raise ValueError(f"SDK ABI {text(abi)} has no first-OS table; use a supported SDK")
    req = requirements(meta)
    floor = os_floor(req["interfaces"], rules)
    minimum = floor
    if "min_system" in meta:
        minimum = version(meta["min_system"], "min_system in game.json")
        if minimum < floor:
            raise ValueError(f"min_system {text(minimum)} is below the OS floor {text(floor)}; "
                             f"remove it or request {text(floor)} or newer")
    return sdk, minimum, floor, req

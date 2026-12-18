"""Compute package compatibility from the checked, complete SDK surface.

Native modules access SystemApi function pointers directly, so even a game
with no declared hardware feature may reach the whole table. Do not equate
an ABI number with an OS version, or guess introduced APIs from source text.
"""
import hashlib
import json
from pathlib import Path

from arclet_compat import BUTTONS, FEATURES, text, version


def capabilities(meta, arduboy):
    display = meta.get("display", ["mono"] if arduboy else ["mono", "color"])
    if not isinstance(display, list) or not display or any(d not in ("mono", "color") for d in display):
        raise ValueError("display must list mono and/or color in game.json")
    groups = {}
    for group in ("requires", "uses"):
        default = {"buttons": ["core"]} if group == "requires" else {}
        entry = meta.get(group, default)
        if not isinstance(entry, dict) or set(entry) - {"buttons", "features", "axes"}:
            raise ValueError(f"{group} must contain only buttons, features, and axes in game.json")
        axes = entry.get("axes", 0)
        if type(axes) is not int or axes not in (0, 2, 4):
            raise ValueError(f"{group}.axes must be 0, 2 or 4 in game.json")
        buttons, features = entry.get("buttons", []), entry.get("features", [])
        if not isinstance(buttons, list) or any(not isinstance(b, str) or b not in BUTTONS.keys() | {"core", "dpad"}
                                                for b in buttons):
            raise ValueError(f"{group}.buttons contains an unknown button in game.json")
        # world/sessions come from their validated project policies rather than manual bit strings.
        if not isinstance(features, list) or any(not isinstance(f, str) or f not in FEATURES.keys() - {"world", "sessions"}
                                                 for f in features):
            raise ValueError(f"{group}.features contains an unknown feature in game.json")
        groups[group] = (buttons, features)
    heap = meta.get("ram", 0)
    target = meta.get("ram_wanted", heap)
    if type(heap) is not int or type(target) is not int or not 0 <= heap <= target <= 0xffffffff:
        raise ValueError("ram and ram_wanted must be non-negative bytes with ram_wanted >= ram in game.json")
    return display, set(groups["requires"][1] + groups["uses"][1])


def resolve(root, meta, abi, arches, *, flash=False, stream=False, server=False, managed_sessions=False):
    root = Path(root)
    config = json.loads((root / "sdk.json").read_bytes())
    sdk = version(config.get("version"), "Pinned SDK version", 65535)
    if meta.get("sdk") != text(sdk):
        raise ValueError(f"game.json must pin the exact SDK used to build: {text(sdk)}")
    policy = json.loads((root / "sdk/compatibility.json").read_bytes())
    if policy["schema"] != 1 or policy["abi"] != text(abi):
        raise ValueError(f"SDK ABI {text(abi)} has no verified minimum Arclet OS; use a supported SDK")
    for path, expected in policy["verified_release"]["surface"].items():
        actual = hashlib.sha256((root / path).read_bytes()).hexdigest()
        if actual != expected:
            raise ValueError(f"No verified minimum Arclet OS for changed SDK header {path}; use a supported SDK")
    floor = version(policy["verified_release"]["release"], "Verified Arclet OS floor", 255)
    game_type = meta.get("type", "native")
    display, features = capabilities(meta, game_type == "arduboy")
    claims = {"format:acl0", f"api:{game_type}", *(f"target:{a}" for a in arches), *(f"mode:{d}" for d in display)}
    if flash:
        claims.add("segment:stream" if stream else "segment:xip")
    if server:
        claims.add("segment:wasm")
        features.update({"server", "match"})
    if "sessions" in meta:
        features.update({"sessions", "match"})
    if "world" in meta:
        features.add("world")
    claims.update(f"feature:{f}" for f in features)
    for claim in sorted(claims):
        if claim not in policy["features"]:
            raise ValueError(f"No verified minimum Arclet OS for {claim}; use a supported SDK/target")
        floor = max(floor, version(policy["features"][claim], f"Minimum for {claim}", 255))
    if managed_sessions:
        if "sessions" not in meta:
            raise ValueError("Matchmaking and Runtime Instances require a sessions policy")
        floor = max(floor, (0, 1, 50))
    minimum = floor
    if "min_system" in meta:
        minimum = version(meta["min_system"], "min_system in game.json", 255)
        if minimum < floor:
            raise ValueError(f"min_system {text(minimum)} is below the verified OS floor {text(floor)}; remove it or request {text(floor)} or newer")
    return sdk, minimum, floor

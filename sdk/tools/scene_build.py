"""Compile Studio schema 1 to immutable tables shared by native and host builds."""
import json
import math
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import arcasset  # noqa: E402
import obj3d  # noqa: E402

NAME = "[a-zA-Z_][a-zA-Z_0-9-]*"
# What a component may be switched off as, in Component of scene.h.
PARTS = {"Sprite": "Look_", "Animation": "Look_", "Tiles": "Look_", "Shape": "Look_", "Model": "Look_", "Box": "Box_", "Box3D": "Box_",
         "Body": "Body_", "Path": "Path_", "Spin": "Spin_", "Text": "Text_", "Button": "Button_", "Particles": "Particles_",
         "Event": "Events_", "Script": "Scripts_"}
# These may be off from the start.
OFF = tuple(name for name in PARTS if name not in ("Particles", "Event"))
BUTTONS = ("a", "b", "up", "down", "left", "right")
ANCHORS = ("top-left", "top", "top-right", "left", "center", "right", "bottom-left", "bottom", "bottom-right")
WHEN = ("still", "moving", "rising", "falling")
# When an Event happens and what it does, with the fields each of them needs.
ON = {"start": (), "touch": ("tag",), "leave": ("tag",), "press": (), "remove": (), "button": ("button",), "every": ("time",),
      "after": ("time",), "number": ("value",), "outside": (), "wall": ()}
DO = {"spawn": ("prefab", "x", "y"), "remove": (), "show": (), "hide": (), "wake": (), "sleep": (), "enable": ("component",),
      "disable": ("component",), "add": ("value", "amount"), "set": ("value", "amount"),
      "play": ("asset", "volume", "pan", "repeat"), "stop": ("asset",), "burst": (), "camera": (), "call": ("name",)}
WHO = ("self", "other", "object")
ALIGN = ("left", "center", "right")
GRAPHIC = ("sprite", "image")
# Asset types a studio.json/assets entry may name.
BOUND = (*GRAPHIC, "sample", "song", "strings", "model")
# Fields of a script that name an asset, and what they may name.
FIELD_ASSETS = {"sprite": GRAPHIC, "sound": ("sample",), "music": ("song",)}
KINDS = ("int", "bool", "object", *FIELD_ASSETS, "scene", "prefab", "spot")
COMPONENTS = {
    "Position2D": {"x", "y"}, "Sprite": {"asset", "frame", "flip"}, "Script": {"source", "values"},
    "Tiles": {"asset", "rows", "solid", "through", "moving", "changes"},
    "Box": {"width", "height", "solid", "through", "tag", "touches"},
    "Camera": {"object", "smooth", "free_x", "free_y", "first"}, "Screen": {"anchor"},
    "Animation": {"clips", "flip"},
    "Text": {"text", "strings", "color", "align", "object"}, "Button": {"target", "first"},
    "Layer": {"order", "move_x", "move_y", "repeat_x", "repeat_y"},
    "Shape": {"form", "width", "height", "fill", "color", "mono"},
    "Particles": {"always", "count", "life", "speed", "direction", "spread", "gravity", "size", "color"},
    "Background": {"color", "mono"}, "Fade": {"style", "time", "color"},
    "Body": {"speed_x", "speed_y", "gravity", "fall", "bounce", "turn", "ledges", "face"},
    "Path": {"x", "y", "time", "wait", "way"},
    "Event": {"when", "tag", "button", "time", "value", "test", "amount", "do"},
    "Position3D": {"x", "y", "z", "yaw", "pitch", "roll"}, "Model": {"asset", "scale", "shadow"},
    "Box3D": {"width", "height", "depth", "x", "y", "z", "solid", "tag", "touches"}, "Spin": {"yaw", "pitch", "roll"},
    "Camera3D": {"object", "turn", "smooth", "horizon", "first"},
    "Light3D": {"yaw", "pitch", "intensity", "ambient", "shadow", "strength", "floor"},
}
for _name in OFF:
    COMPONENTS[_name].add("enabled")
ACT = {"do", "who", "object", *(k for need in DO.values() for k in need)}
WAYS = ("back", "loop", "once")
TESTS = {"at-least": "Least", "less": "Less", "equal": "Equal"}
SEVERAL = ("Script", "Particles", "Event")
FORMS = {"rect": "Rect", "circle": "Circle", "line": "Line", "line-up": "Rise"}
CLIP = {"name", "asset", "frames", "ms", "loop", "when", "next", "sound"}
# Fields that may be left out, and what they are then.
DEFAULTS = {"Script": {"values": {}}, "Sprite": {"frame": 0, "flip": False}, "Animation": {"flip": False},
            "Tiles": {"through": [], "moving": [], "changes": False}, "Box": {"through": False, "tag": "", "touches": ""},
            "Camera": {"smooth": 0, "free_x": 0, "free_y": 0, "first": False}, "Camera3D": {"first": False},
            "Event": {"tag": "", "button": None, "time": 1000, "value": None, "test": "at-least", "amount": 1}}
for _name in OFF:
    DEFAULTS.setdefault(_name, {})["enabled"] = True
ACT_DEFAULTS = {"who": "self", "object": None, "prefab": None, "x": 0, "y": 0, "component": None, "value": None, "amount": 1,
                "asset": None, "volume": 12, "pan": 0, "repeat": False, "name": None}
SCENE_ONLY = ("Camera", "Background", "Fade", "Camera3D", "Light3D")
IN_SPACE = ("Position3D", "Model", "Box3D", "Spin", "Camera3D")
# What an object in 3D cannot have: these draw or move on the flat screen.
FLAT = ("Position2D", "Sprite", "Animation", "Tiles", "Shape", "Layer", "Particles", "Box", "Body", "Path", "Camera", "Screen", "Text", "Button")
SHADES = ("none", "map", "floor")


def require(ok, message):
    if not ok:
        raise ValueError(f"scene: {message}")


def whole(value, low, high):
    return type(value) is int and low <= value <= high


def load(path):
    def unique(pairs):
        data = dict(pairs)
        require(len(data) == len(pairs), f"{path}: duplicate key")
        return data
    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def symbol(value):
    require(isinstance(value, str) and re.fullmatch(r"[a-zA-Z_]\w*", value, re.ASCII), f"invalid symbol {value}")
    return value


def local(root, path):
    require(path.is_file() and path.resolve().is_relative_to(root), f"missing or external file {path}")
    return path


def rotation(yaw, pitch, roll):
    """Rows right, up and forward of a turn, as the 3D driver does it: roll, then pitch, then yaw."""
    sy, cy, sp, cp, sr, cr = (f(math.radians(a)) for a in (yaw, pitch, roll) for f in (math.sin, math.cos))
    r, u, f = (cy, 0, -sy), (-sy * sp, cp, -cy * sp), (sy * cp, sp, cy * cp)
    return [[a * cr + b * sr for a, b in zip(r, u)], [b * cr - a * sr for a, b in zip(r, u)], list(f)]


def nested(outer, place):
    """A place given inside another one, as a place of the world."""
    if outer is None:
        return place
    if not any(outer[3:]):
        return tuple(a + b for a, b in zip(outer[:3], place[:3])) + place[3:]
    m, n = rotation(*outer[3:]), rotation(*place[3:])
    at = [o + sum(place[i] * m[i][k] for i in range(3)) for k, o in enumerate(outer[:3])]
    right, up, forward = ([sum(row[i] * m[i][k] for i in range(3)) for k in range(3)] for row in n)
    pitch = math.asin(max(-1, min(1, forward[1])))
    if abs(forward[1]) > .99999:  # straight up or down: yaw and roll are one turn
        yaw, roll = math.atan2(-right[2], right[0]), 0
    else:
        yaw = math.atan2(forward[0], forward[2])
        flat, over, _ = rotation(math.degrees(yaw), math.degrees(pitch), 0)
        roll = math.atan2(sum(a * b for a, b in zip(right, over)), sum(a * b for a, b in zip(right, flat)))
    return (*(round(v) for v in at), *(round(math.degrees(a)) for a in (yaw, pitch, roll)))


class Part:
    """A component with the scopes its links to objects belong to: a prefab's own links
    stay inside the instance, the values the instance changes link to what is around it."""

    def __init__(self, component, scope):
        self.data, self.scope, self.outer, self.changed = component, scope, scope, ()

    def override(self, changes, outer):
        c, result = self.data, Part(dict(self.data), self.scope)
        known = c.get("values", {}) if c["type"] == "Script" else COMPONENTS[c["type"]]
        for key in changes:
            require(key in known, f"{c['id']}: unknown override {key}")
        if c["type"] == "Script":
            result.data["values"] = {**known, **changes}
        else:
            result.data.update(changes)
        result.outer, result.changed = outer, tuple(changes)
        return result

    def __getitem__(self, key):
        return self.data[key]

    def where(self, key):
        return self.outer if key in self.changed else self.scope


class Row:
    """An object of the running scene. Other objects may know it by several names."""

    def __init__(self, names, parts, x, y, visible, anchor, space=None):
        self.names, self.parts, self.space = names, parts, space
        self.x, self.y, self.visible, self.anchor = x, y, visible, anchor
        self.id = names[0]


def flatten(doc, prefabs, prefix="", offset=(0, 0), ancestors=(), shown=True, anchor=None, overrides=None, outer="", around=None):
    """The objects in drawing order. An instance is the first object of its prefab, with
    the components of both; the others follow it."""
    require(doc["id"] not in ancestors, "recursive prefab")
    objects = {o["id"]: o for o in doc["objects"]}
    overrides = overrides or {}
    require(set(overrides) <= {c["id"] for o in doc["objects"] for c in o["components"]},
            f"{prefix}: override of a component the prefab does not have")
    for obj in objects.values():
        x, y = offset
        visible, screen, chain = shown, anchor, []
        parent, seen = obj, set()
        while True:
            require(parent["id"] not in seen, "parent cycle")
            seen.add(parent["id"])
            visible = visible and parent.get("visible", True)
            for c in parent["components"]:
                if c["type"] == "Position2D":
                    x += c["x"]
                    y += c["y"]
                elif c["type"] == "Position3D":
                    chain.append(tuple(c[k] for k in ("x", "y", "z", "yaw", "pitch", "roll")))
                elif c["type"] == "Screen":
                    require(screen is None, f"{obj['id']}: Screen inside another Screen")
                    screen = c["anchor"]
            if "parent" not in parent:
                break
            require(parent["parent"] in objects, "missing parent")
            parent = objects[parent["parent"]]
        require(-32768 <= x <= 32767 and -32768 <= y <= 32767, "position outside int16")
        space = around
        for place in reversed(chain):
            space = nested(space, place)
        require(space is None or all(-32768 <= v <= 32767 for v in space), "position outside int16")
        parts = [Part(c, prefix) for c in obj["components"]]
        parts = [p.override(overrides[p["id"]], outer) if p["id"] in overrides else p for p in parts]
        row, rest = Row([prefix + obj["id"]], parts, x, y, visible, screen, space), []
        if "prefab" in obj:
            require(obj["prefab"] in prefabs, "unknown prefab")
            rest = list(flatten(prefabs[obj["prefab"]], prefabs, prefix + obj["id"] + ".", (x, y),
                                ancestors + (doc["id"],), visible, screen, obj.get("overrides"), prefix, space))
            if rest:
                root = rest.pop(0)
                inside = [p for p in root.parts if p["type"] not in ("Position2D", "Position3D")]
                row = Row(row.names + root.names, parts + inside, root.x, root.y, root.visible, root.anchor, root.space)
        yield row
        yield from rest


def shape(c, kind):
    """The fields of one component; what they refer to is checked when its scene is compiled."""
    at, name = c["id"], c["type"]
    require(name in COMPONENTS, f"{at}: unknown component")
    required = COMPONENTS[name] - DEFAULTS.get(name, {}).keys()
    require({"id", "type"} | required <= set(c) <= {"id", "type"} | COMPONENTS[name], f"{at}: invalid component fields")
    require(kind == "scene" or name not in SCENE_ONLY, f"{at}: {name} belongs to a scene, not to a prefab")
    c, ok = {**DEFAULTS.get(name, {}), **c}, True
    if name == "Position2D":
        ok = type(c["x"]) is int and type(c["y"]) is int
    elif name == "Tiles":
        ok = (isinstance(c["rows"], list) and all(isinstance(r, str) for r in c["rows"])
              and all(isinstance(c[k], list) and all(whole(n, 0, 254) for n in c[k]) for k in ("solid", "through"))
              and isinstance(c["moving"], list) and len(c["moving"]) <= 64 and type(c["changes"]) is bool
              and all(set(m) == {"tile", "count", "ms"} and whole(m["tile"], 0, 254) and whole(m["count"], 2, 254)
                      and whole(m["ms"], 20, 60000) for m in c["moving"]))
    elif name == "Box":
        ok = whole(c["width"], 1, 32767) and whole(c["height"], 1, 32767) and all(type(c[k]) is bool for k in ("solid", "through"))
        ok = ok and all(isinstance(c[k], str) and re.fullmatch(f"({NAME})?", c[k]) for k in ("tag", "touches"))
    elif name == "Camera":
        ok = whole(c["smooth"], 0, 2000) and whole(c["free_x"], 0, 4096) and whole(c["free_y"], 0, 4096) and type(c["first"]) is bool
    elif name == "Body":
        ok = (whole(c["speed_x"], -2000, 2000) and whole(c["speed_y"], -2000, 2000) and whole(c["gravity"], -4000, 4000)
              and whole(c["fall"], 0, 2000) and whole(c["bounce"], 0, 100) and all(type(c[k]) is bool for k in ("turn", "ledges", "face")))
    elif name == "Path":
        ok = (type(c["x"]) is int and type(c["y"]) is int and whole(c["x"], -32768, 32767) and whole(c["y"], -32768, 32767)
              and whole(c["time"], 50, 60000) and whole(c["wait"], 0, 60000) and c["way"] in WAYS)
    elif name == "Event":
        ok = (c["when"] in ON and c["test"] in TESTS and whole(c["amount"], -2147483648, 2147483647) and whole(c["time"], 50, 60000)
              and (c["button"] in BUTTONS if c["when"] == "button" else True) and (c["value"] is not None or c["when"] != "number")
              and isinstance(c["tag"], str) and re.fullmatch(f"({NAME})?", c["tag"]) and isinstance(c["do"], list) and len(c["do"]) <= 32)
        for a in c["do"] if ok else ():
            require(isinstance(a, dict) and a.get("do") in DO and set(a) <= ACT, f"{at}: invalid action")
            a = {**ACT_DEFAULTS, **a}
            missing = [k for k in DO[a["do"]] if a[k] is None]
            require(not missing, f"{at}: {a['do']} needs {', '.join(missing)}")
            require(a["who"] in WHO and (a["who"] != "object" or a["object"] is not None), f"{at}: {a['do']} needs an object")
            require(a["who"] != "other" or c["when"] in ("touch", "leave"), f"{at}: only a touch has another object")
            require(whole(a["x"], -32768, 32767) and whole(a["y"], -32768, 32767) and whole(a["amount"], -2147483648, 2147483647)
                    and whole(a["volume"], 0, 15) and whole(a["pan"], -100, 100) and type(a["repeat"]) is bool
                    and (a["component"] is None or a["component"] in PARTS)
                    and (a["name"] is None or isinstance(a["name"], str) and re.fullmatch(NAME, a["name"])), f"{at}: invalid {a['do']}")
    elif name == "Position3D":
        ok = all(whole(c[k], -32768, 32767) for k in "xyz") and all(whole(c[k], -360, 360) for k in ("yaw", "pitch", "roll"))
    elif name == "Model":
        ok = whole(c["scale"], 1, 10000) and type(c["shadow"]) is bool
    elif name == "Box3D":
        ok = (all(whole(c[k], 1, 32767) for k in ("width", "height", "depth")) and all(whole(c[k], -32768, 32767) for k in "xyz")
              and type(c["solid"]) is bool and all(isinstance(c[k], str) and re.fullmatch(f"({NAME})?", c[k]) for k in ("tag", "touches")))
    elif name == "Spin":
        ok = all(whole(c[k], -3600, 3600) for k in ("yaw", "pitch", "roll"))
    elif name == "Camera3D":
        ok = type(c["turn"]) is bool and whole(c["smooth"], 0, 2000) and whole(c["horizon"], 0, 119) and type(c["first"]) is bool
    elif name == "Light3D":
        ok = (whole(c["yaw"], -360, 360) and whole(c["pitch"], -90, 90) and all(whole(c[k], 0, 255) for k in ("intensity", "ambient", "strength"))
              and c["shadow"] in SHADES and whole(c["floor"], -32768, 32767))
    elif name == "Screen":
        ok = c["anchor"] in ANCHORS
    elif name == "Sprite":
        ok = whole(c["frame"], 0, 65535) and type(c["flip"]) is bool
    elif name == "Text":
        ok = isinstance(c["text"], str) and whole(c["color"], 0, 254) and c["align"] in ALIGN
    elif name == "Button":
        ok = type(c["first"]) is bool
    elif name == "Layer":
        ok = (whole(c["order"], -1000, 1000) and whole(c["move_x"], 0, 100) and whole(c["move_y"], 0, 100)
              and type(c["repeat_x"]) is bool and type(c["repeat_y"]) is bool)
    elif name == "Shape":
        ok = (c["form"] in FORMS and whole(c["width"], 1, 4096) and whole(c["height"], 1, 4096)
              and type(c["fill"]) is bool and whole(c["color"], 0, 254) and whole(c["mono"], 0, 254))
    elif name == "Particles":
        ok = (type(c["always"]) is bool and whole(c["count"], 1, 64) and whole(c["life"], 10, 10000) and whole(c["speed"], 0, 1000)
              and whole(c["direction"], 0, 359) and whole(c["spread"], 0, 360) and whole(c["gravity"], -2000, 2000)
              and whole(c["size"], 1, 16) and whole(c["color"], 0, 254))
    elif name == "Background":
        ok = whole(c["color"], 0, 254) and whole(c["mono"], 0, 254)
    elif name == "Fade":
        ok = c["style"] in ("curtain", "blinds") and whole(c["time"], 50, 5000) and whole(c["color"], 0, 254)
    elif name == "Animation":
        ok = type(c["flip"]) is bool and isinstance(c["clips"], list) and 0 < len(c["clips"]) <= 100
        names = [clip.get("name") for clip in c["clips"]] if ok else []
        ok = ok and len(set(names)) == len(names) and all(
            set(clip) == CLIP and isinstance(clip["name"], str) and re.fullmatch(NAME, clip["name"])
            and isinstance(clip["frames"], list) and 0 < len(clip["frames"]) <= 1000
            and all(whole(f, 0, 65535) for f in clip["frames"]) and whole(clip["ms"], 1, 60000)
            and type(clip["loop"]) is bool and (clip["when"] is None or clip["when"] in WHEN)
            and (clip["next"] is None or clip["next"] in names) for clip in c["clips"])
    if name in OFF:
        ok = ok and type(c["enabled"]) is bool
    require(ok, f"{at}: invalid {name}")


def cells(component):
    """Tile numbers of a layer by rows; -1 is empty."""
    try:
        rows = [[int(v) for v in row.split(",")] if row else [] for row in component["rows"]]
    except ValueError:
        raise ValueError(f"scene: {component['id']}: invalid tile row") from None
    cols = max(map(len, rows), default=0)
    require(cols and cols <= 65535 and len(rows) <= 65535, f"{component['id']}: empty tile layer")
    require(all(-1 <= v <= 254 for row in rows for v in row), f"{component['id']}: tile numbers are -1 to 254")
    return [row + [-1] * (cols - len(row)) for row in rows]


def frames(root, entry):
    """Frame size and number of frames of a sprite, from the header of its PNG."""
    head = local(root, root / entry["file"]).read_bytes()[:24]
    require(head[:8] == b"\x89PNG\r\n\x1a\n" and len(head) == 24, f"{entry['file']}: not a PNG")
    w, h = int.from_bytes(head[16:20], "big"), int.from_bytes(head[20:24], "big")
    fw, fh = entry.get("frame", [w, h])
    return fw, fh, (w // fw) * (h // fh)


def palette(root, entries):
    """The RGB565 colours of the game, for the 3D that is mixed with them."""
    palettes = [a for a in entries if a["type"] == "palette"]
    if palettes:
        _, _, rows = arcasset.read_png(local(root, root / palettes[-1]["file"]))
        colors = list(dict.fromkeys((r, g, b) for row in rows for r, g, b, a in row if a >= 128))
    elif any(a["type"] == "model" for a in entries):
        ctx = arcasset.Ctx(str(root))
        arcasset.model_palette(ctx, entries)
        colors = ctx.palette
    else:
        colors = arcasset.default_palette()
    return [arcasset.rgb565(*c) for c in colors] or [0]


class Assets:
    def __init__(self, root, bindings, register):
        self.root = root
        meta = load(root / "game.json") if (root / "game.json").exists() else {}
        self.mono = "mono" in meta.get("display", ["mono"])
        entries = load(root / "assets.json") if (root / "assets.json").exists() else []
        self.entries = {a["name"]: a for a in entries}
        require(len(self.entries) == len(entries), "duplicate asset name")
        self.bindings = bindings
        self.palette = [symbol(a["name"]) for a in entries if a["type"] == "palette"]
        if not self.palette and any(a["type"] == "model" for a in entries):
            self.palette = ["model_palette"]
        self.palette_colors = palette(root, entries)
        for key, name in bindings.items():
            register(key)
            require(self.entries.get(symbol(name), {}).get("type") in BOUND, f"{key}: missing asset {name}")

    def __call__(self, ident, types, at):
        require(isinstance(ident, str) and ident in self.bindings, f"{at}: unknown asset {ident}")
        entry = self.entries[self.bindings[ident]]
        require(entry["type"] in types, f"{at}: expected {' or '.join(types)}, not {entry['type']}")
        return entry

    def pair(self, ident, at):
        """The C++ sprites of a graphic on Color and Mono."""
        entry = self(ident, GRAPHIC, at)
        name = entry["name"]
        color = "&" + name + "_color" * (entry["type"] == "image")
        return color, f"&{name}_mono" if self.mono else color

    def sound(self, ident, at, types=("sample",)):
        return "nullptr" if ident is None else "&" + self(ident, types, at)["name"]


def text(value):
    return json.dumps(value, ensure_ascii=False)


def flag(value):
    return "true" if value else "false"


class Scene:
    """The tables of one scene. Names of its arrays end in the numbers of the scene and object."""

    def __init__(self, number, doc, rows, slots, order, scripts, assets, game):
        self.number, self.doc, self.rows, self.slots, self.game = number, doc, rows, slots, game
        self.order, self.scripts, self.assets = order, scripts, assets
        self.source, self.cameras = [], []
        self.width, self.height = 0, 0
        self.background, self.fade, self.particles = None, None, False
        self.sun, self.models, self.deep, self.eye = None, [], False, False
        self.buttons = set()

    def target(self, ident, at):
        require(isinstance(ident, str) and ident in self.order, f"{at}: unknown scene {ident}")
        return self.order[ident]

    def slot(self, part, key, at):
        ident = part["values"][key] if part["type"] == "Script" else part[key]
        if ident is None:
            return -1
        require(self.doc["id"] in self.slots, f"{at}: {self.doc['id']} appears during the game, so it cannot link to an object")
        slots = self.slots[self.doc["id"]]
        require(isinstance(ident, str) and "." not in ident and part.where(key) + ident in slots,
                f"{at}: unknown object {ident}")
        return slots[part.where(key) + ident]

    def array(self, kind, name, values):
        self.source.append(f"const {kind} {name}[] = {{" + ",".join(values) + "};")
        return name

    def fields(self, c, name):
        at = c["id"]
        require(c["source"] in self.scripts, f"{at}: unregistered script")
        spec, params, rows = self.scripts[c["source"]], c.data.get("values", {}), []
        require(params.keys() == spec["fields"].keys(), f"{at}: script fields mismatch")
        for key, kind in spec["fields"].items():
            value, where, more = params[key], f"{at}.{key}", ""
            if kind == "object":
                value = self.slot(c, key, where)
            elif kind == "scene":
                require(value is None or value in self.order, f"{where}: unknown scene {value}")
                more = "" if value is None else "," + text(value)
                value = 0
            elif kind == "prefab":
                more = "" if value is None else "," + self.game.prefab(value, where)
                value = 0
            elif kind == "spot":
                if value is not None:
                    home = [ident for ident, found in self.game.slots.items() if value in found]
                    require(home and "." not in value, f"{where}: unknown object {value}")
                    more = "," + self.game.spot(home[0], self.game.rows[home[0]][self.game.slots[home[0]][value]].id)
                value = 0
            elif kind == "sprite":
                more = "" if value is None else "," + ",".join(self.assets.pair(value, where))
                value = 0
            elif kind in FIELD_ASSETS:
                more = "" if value is None else "," + self.assets.sound(value, where, FIELD_ASSETS[kind])
                value = 0
            else:
                require(type(value) is (int if kind == "int" else bool) and -2147483648 <= value <= 2147483647,
                        f"{where}: expected {kind}")
            rows.append(f'{{"{key}",{int(value)},Kind::{kind.title()}{more}}}')
        if rows:
            self.array("Field", name, rows)
        return f"{{&game_scripts::{spec['type']},{name if rows else 'nullptr'},{len(rows)}}}"

    def tiles(self, c, x, y, anchor, name):
        at = c["id"]
        entry = self.assets(c["asset"], ("sprite",), at)
        color, mono = self.assets.pair(c["asset"], at)
        w, h, count = frames(self.assets.root, entry)
        rows = cells(c)
        require(all(v < count for row in rows for v in row), f"{at}: a tile the sprite does not have")
        if anchor is None:
            self.width = max(self.width, x + len(rows[0]) * w)
            self.height = max(self.height, y + len(rows) * h)
        c = {**DEFAULTS["Tiles"], **c.data}

        def mask(key):
            bits = bytearray(32)
            for n in c[key]:
                bits[n >> 3] |= 1 << (n & 7)
            return self.array("uint8_t", f"{name}_{key}", map(str, bits)) if c[key] else "nullptr"
        solid, through, moving = mask("solid"), mask("through"), "nullptr"
        require(all(m["tile"] + m["count"] <= count for m in c["moving"]), f"{at}: a tile the sprite does not have")
        if c["moving"]:
            moving = self.array("Moving", name + "_moving", (f"{{{m['tile']},{m['count']},{m['ms']}}}" for m in c["moving"]))
        data = self.array("uint8_t", name + "_map", (str(v & 255) for row in rows for v in row))
        self.source.append(f"const Tiles {name} = {{{color},{mono},{{{len(rows[0])},{len(rows)},{w},{h},{data}}},{solid},"
                           f"{through},{moving},{len(c['moving'])},{flag(c['changes'])}}};")
        return "&" + name

    def clips(self, c, name):
        at, rows = c["id"], []
        names = [clip["name"] for clip in c["clips"]]
        for i, clip in enumerate(c["clips"]):
            where = f"{at}/{clip['name']}"
            entry = self.assets(clip["asset"], GRAPHIC, where)
            count = frames(self.assets.root, entry)[2] if entry["type"] == "sprite" else 1
            require(max(clip["frames"]) < count, f"{where}: a frame the sprite does not have")
            data = self.array("uint16_t", f"{name}_{i}", map(str, clip["frames"]))
            color, mono = self.assets.pair(clip["asset"], where)
            when = (clip["when"] or "never").title()
            following = -1 if clip["next"] is None else names.index(clip["next"])
            rows.append(f'{{"{clip["name"]}",{color},{mono},{data},{len(clip["frames"])},{clip["ms"]},{flag(clip["loop"])},'
                        f'When::{when},{following},{self.assets.sound(clip["sound"], where)}}}')
        return self.array("Clip", name, rows)

    def label(self, c, name):
        at, strings, key = c["id"], "nullptr", 0
        words = text(c["text"])
        if c["strings"] is not None:
            entry = self.assets(c["strings"], ("strings",), at)
            table = load(local(self.assets.root, self.assets.root / entry["file"]))["en"]
            require(c["text"] in table, f"{at}: no text {c['text']} in {entry['file']}")
            strings, key, words = "&" + entry["name"], list(table).index(c["text"]), "nullptr"
        self.source.append(f"const Text {name} = {{{words},{strings},{key},{c['color']},{ALIGN.index(c['align'])},"
                           f"{self.slot(c, 'object', at)}}};")
        return "&" + name

    def object(self, j, row):
        ident, i, x, y, visible, anchor = row.id, self.number, row.x, row.y, row.visible, row.anchor
        by = {}
        for c in row.parts:
            by.setdefault(c["type"], []).append(c)
        for name, found in by.items():
            require(len(found) == 1 or name in SEVERAL, f"{ident}: multiple {name} components")
        require(sum(name in by for name in ("Sprite", "Tiles", "Animation", "Shape")) <= 1,
                f"{ident}: only one of Sprite, Tiles, Animation and Shape")
        one = lambda name: by[name][0] if name in by else None
        full = lambda c: {**DEFAULTS.get(c["type"], {}), **c.data}
        frame, flip = 0, False
        script = color = mono = "nullptr"
        parts = {}
        off = {PARTS[c["type"]] for c in row.parts if c["type"] in OFF and c["type"] != "Script" and not full(c)["enabled"]}
        if c := one("Sprite"):
            color, mono = self.assets.pair(c["asset"], ident)
            frame, flip = full(c)["frame"], full(c)["flip"]
            entry = self.assets(c["asset"], GRAPHIC, ident)
            require(frame < (frames(self.assets.root, entry)[2] if entry["type"] == "sprite" else 1),
                    f"{ident}: a frame the sprite does not have")
        if found := by.get("Script"):
            require(len(found) <= 8, f"{ident}: at most 8 scripts")
            require(len({c["source"] for c in found}) == len(found), f"{ident}: the same script twice")
            script = self.array("Script", f"scripts_{i}_{j}", [self.fields(c, f"fields_{i}_{j}_{k}") for k, c in enumerate(found)])
            off |= {f"1u<<{16 + k}" for k, c in enumerate(found) if not full(c)["enabled"]}
        if row.space is not None or any(name in by for name in IN_SPACE):
            parts["space"] = self.space(by, row, f"space_{i}_{j}")
        if c := one("Light3D"):
            require(self.sun is None, f"{ident}: one Light3D per scene")
            self.sun = c
        box = full(one("Box")) if "Box" in by else dict(width=0, height=0, solid=False, through=False, tag="", touches="")
        if c := one("Tiles"):
            parts["tiles"] = self.tiles(c, x, y, anchor, f"tiles_{i}_{j}")
        if c := one("Animation"):
            parts["clips"], parts["clip_count"] = self.clips(c, f"clips_{i}_{j}"), len(c["clips"])
            flip = full(c)["flip"]
        if c := one("Layer"):
            self.source.append(f"const Layer layer_{i}_{j} = {{{c['order']},{c['move_x']},{c['move_y']},"
                               f"{flag(c['repeat_x'])},{flag(c['repeat_y'])}}};")
            parts["layer"] = f"&layer_{i}_{j}"
        if c := one("Shape"):
            self.source.append(f"const Shape shape_{i}_{j} = {{Form::{FORMS[c['form']]},{flag(c['fill'])},{c['color']},{c['mono']},"
                               f"{c['width']},{c['height']}}};")
            parts["shape"] = f"&shape_{i}_{j}"
        if "Particles" in by:
            self.particles = True
            parts["bursts"] = self.array("Burst", f"bursts_{i}_{j}", (
                f"{{{flag(c['always'])},{c['count']},{c['size']},{c['color']},{c['life']},{c['speed']},"
                f"{c['direction']},{c['spread']},{c['gravity']}}}" for c in by["Particles"]))
            parts["burst_count"] = len(by["Particles"])
        if c := one("Background"):
            require(self.background is None, f"{ident}: one Background per scene")
            self.background = c["color"], c["mono"]
        if c := one("Fade"):
            require(self.fade is None, f"{ident}: one Fade per scene")
            self.fade = c
        if c := one("Text"):
            parts["text"] = self.label(c, f"text_{i}_{j}")
        if c := one("Button"):
            target = -1 if c["target"] is None else self.target(c["target"], ident)
            self.source.append(f"const Button button_{i}_{j} = {{{target},{flag(c['first'])}}};")
            parts["button"] = f"&button_{i}_{j}"
            self.buttons.update(("a", "up", "down", "left", "right"))
        for key in ("solid", "through"):
            if box[key]:
                parts[key] = "true"
        if "Box3D" in by:
            box = {**box, "tag": one("Box3D")["tag"], "touches": one("Box3D")["touches"]}
        for key in ("tag", "touches"):
            if box[key]:
                parts[key] = text(box[key])
        if c := one("Body"):
            require(box["width"], f"{ident}: Body needs a Box")
            self.source.append(f"const Body body_{i}_{j} = {{{c['speed_x']},{c['speed_y']},{c['gravity']},{c['fall']},{c['bounce']},"
                               f"{flag(c['turn'])},{flag(c['ledges'])},{flag(c['face'])}}};")
            parts["body"] = f"&body_{i}_{j}"
        if c := one("Path"):
            require("Body" not in by, f"{ident}: only one of Body and Path")
            self.source.append(f"const Path path_{i}_{j} = {{{c['x']},{c['y']},{c['time']},{c['wait']},Way::{c['way'].title()}}};")
            parts["path"] = f"&path_{i}_{j}"
        if "Event" in by:
            require(len(by["Event"]) <= 16, f"{ident}: at most 16 events")
            parts["events"] = self.array("Event", f"events_{i}_{j}", [
                self.event(c, by, f"acts_{i}_{j}_{k}") for k, c in enumerate(by["Event"])])
            parts["event_count"] = len(by["Event"])
        if c := one("Camera"):
            v = full(c)
            self.source.append(f"const Camera camera_{i}_{j} = {{{-1 if c['object'] is None else self.slot(c, 'object', ident)},"
                               f"{v['smooth']},{v['free_x']},{v['free_y']}}};")
            parts["camera"] = f"&camera_{i}_{j}"
            self.cameras.append((self.slot_of(row), v["first"]))
        table = "nullptr"
        if parts:
            defaults = dict(tiles="nullptr", clips="nullptr", text="nullptr", button="nullptr", layer="nullptr", shape="nullptr",
                            bursts="nullptr", body="nullptr", path="nullptr", events="nullptr", camera="nullptr", space="nullptr",
                            tag="nullptr", touches="nullptr", clip_count=0, burst_count=0, event_count=0, solid="false", through="false")
            self.source.append(f"const Parts parts_{i}_{j} = {{" + ",".join(str(v) for v in {**defaults, **parts}.values()) + "};")
            table = f"&parts_{i}_{j}"
        off = "|".join(sorted(off)) or "0"
        more = f",{off},{frame},{flag(flip)}" if off != "0" or frame or flip else ""
        place = 0 if anchor is None else 1 + ANCHORS.index(anchor)
        return (f'{{"{ident}",{script},{color},{mono},{table},{x},{y},{box["width"]},{box["height"]},'
                f"{len(by.get('Script', ()))},{place},{flag(visible)}{more}}}")

    def event(self, c, by, name):
        """One row of an object's events, and the list of what it does."""
        at, e = c["id"], {**DEFAULTS["Event"], **c.data}
        if e["when"] == "press":
            require("Button" in by, f"{at}: a press needs a Button")
        if e["when"] in ("touch", "leave"):
            require("Box" in by or "Box3D" in by, f"{at}: a touch needs a Box")
        if e["when"] == "wall":
            require("Body" in by, f"{at}: a wall needs a Body")
        if e["when"] == "button":
            self.buttons.add(e["button"])
        rows = []
        for a in e["do"]:
            a = {**ACT_DEFAULTS, **a}
            do, what, amount, x, y, data, slot = a["do"], a["do"].title(), 0, 0, 0, "nullptr", -1
            if a["who"] == "object":
                slot = self.slot(Part({"type": "Event", "object": a["object"]}, c.where("do")), "object", at)
            own = {p["type"] for p in self.rows[slot].parts} if slot >= 0 else set(by)
            sure = a["who"] != "other"
            if do == "spawn":
                data, x, y = self.game.prefab(a["prefab"], at), a["x"], a["y"]
            elif do in ("add", "set"):
                amount, x = number(a["amount"]), self.game.value(a["value"], at)
            elif do in ("enable", "disable"):
                require(not sure or a["component"] in own, f"{at}: {do}: the object has no {a['component']}")
                amount = PARTS[a["component"]]
            elif do in ("play", "stop"):
                asset = self.assets(a["asset"], ("sample", "song"), at)
                data, what = "&" + asset["name"], ("Stop" if do == "stop" else "") + ("Music" if asset["type"] == "song" else "Sound")
                if do == "play":
                    amount, x, y = a["volume"], a["pan"], int(a["repeat"])
            elif do == "burst":
                require(not sure or "Particles" in own, f"{at}: burst: the object has no Particles")
            elif do == "camera":
                require(not sure or own & {"Camera", "Camera3D"}, f"{at}: camera: the object has no Camera")
            elif do == "call":
                require(not sure or "Script" in own, f"{at}: call: the object has no Script")
                data = text(a["name"])
            rows.append(f"{{Do::{what},Who::{a['who'].title()},{slot},{amount},{x},{y},{data}}}")
        value = -1 if e["value"] is None else self.game.value(e["value"], at)
        button = "0" if e["when"] != "button" else "ARC_BTN_" + e["button"].upper()
        return (f"{{On::{e['when'].title()},{len(rows)},Test::{TESTS[e['test']]},{value},{number(e['amount'])},{e['time']},{button},"
                f"{text(e['tag']) if e['tag'] else 'nullptr'},{self.array('Act', name, rows) if rows else 'nullptr'}}}")

    def space(self, by, row, name):
        """An object in 3D."""
        at = row.id
        flat = [c for c in by if c in FLAT]
        require(not flat, f"{at}: an object in 3D cannot have {', '.join(flat)}")
        require(row.space is not None, f"{at}: {', '.join(c for c in by if c in IN_SPACE)} needs a Position3D")
        self.deep = True
        model = box = "nullptr"
        camera, shadow, spin = "nullptr", "true", (0, 0, 0)
        if "Model" in by:
            c = by["Model"][0]
            model = "&" + self.game.model(self.assets(c["asset"], ("model",), at), c["scale"])
            shadow = flag(c["shadow"])
            if model not in self.models:
                self.models.append(model)
        if "Box3D" in by:
            c = by["Box3D"][0]
            self.source.append(f"const Box3 {name}_box = {{" + ",".join(
                str(c[k]) for k in ("width", "height", "depth", "x", "y", "z")) + f",{flag(c['solid'])}}};")
            box = f"&{name}_box"
        if "Spin" in by:
            spin = tuple(by["Spin"][0][k] for k in ("yaw", "pitch", "roll"))
        if "Camera3D" in by:
            c = by["Camera3D"][0]
            self.source.append(f"const Camera3 {name}_camera = {{{self.slot(c, 'object', at)},{c['smooth']},{flag(c['turn'])},{c['horizon']}}};")
            camera = f"&{name}_camera"
            self.cameras.append((self.slot_of(row), {**DEFAULTS["Camera3D"], **c.data}["first"]))
            self.eye = True
        self.source.append(f"const Space {name} = {{{{{','.join(map(str, row.space))},{{}}}},{model},{box},"
                           f"{{{','.join(map(str, spin))}}},{shadow},{camera}}};")
        return "&" + name

    def slot_of(self, row):
        return self.slots[self.doc["id"]][row.names[0]]

    def depth(self):
        """The 3D of the scene, or null."""
        if not self.deep:
            return "nullptr"
        i, models = self.number, list(self.models)
        models += [m for m in self.game.spawned if m not in models]
        require(self.eye, f"{self.doc['id']}: a scene in 3D needs a Camera3D")
        require(len(models) <= 100, f"{self.doc['id']}: at most 100 different models in a scene")
        textures = list(dict.fromkeys(t for m in models for t in self.game.painted[m]))
        c = self.sun or {"yaw": -30, "pitch": 45, "intensity": 192, "ambient": 64, "shadow": "none", "strength": 112, "floor": 0}
        # The light comes from there.
        yaw, pitch = math.radians(c["yaw"]), math.radians(c["pitch"])
        sun = [round(1000 * v) for v in (math.sin(yaw) * math.cos(pitch), math.sin(pitch), -math.cos(yaw) * math.cos(pitch))]
        lists = []
        for kind, key, found in (("arc::r3d::Model *const", "models", models), ("arc::r3d::Texture *const", "textures", textures)):
            lists.append(self.array(kind, f"{key}_{i}", found) if found else "nullptr")
        back = self.assets.palette_colors
        clear = back[self.background[0]] if self.background and self.background[0] < len(back) else back[0]
        self.source.append(f"const Depth depth_{i} = {{{lists[0]},{lists[1]},{len(models)},{len(textures)},"
                           f"{{{{{sun[0]},{sun[1]},{sun[2]}}},{c['intensity']},{c['ambient']}}},"
                           f"Shade3::{c['shadow'].title()},{c['strength']},{c['floor']},{clear}}};")
        return f"&depth_{i}"

    def compile(self, actors):
        i = self.number
        table = self.array("Definition", f"objects_{i}", ("\n" + a for a in actors)) if actors else "nullptr"
        chosen = [slot for slot, first in self.cameras if first]
        require(len(chosen) <= 1, f"{self.doc['id']}: only one camera is the first")
        camera = (chosen or [slot for slot, _ in self.cameras] or [-1])[0]
        require(self.width <= 32767 and self.height <= 32767, f"{self.doc['id']}: larger than 32767 pixels")
        fade = self.fade or dict(time=0, color=0, style="")
        more = (f",{','.join(map(str, self.background or (0, 0)))},{flag(self.particles or self.game.particles)}"
                f",{fade['time']},{fade['color']},{flag(fade['style'] == 'blinds')}")
        if self.deep:
            more += "," + self.depth()
        return (f'{{"{self.doc["id"]}",{table},{len(actors)},'
                f"{camera},{self.width},{self.height}{more}}}")


def number(value):
    return "INT32_MIN" if value == -2147483648 else str(value)


class Game:
    """What all scenes share: the numbers of the game and the prefabs that appear while it runs."""

    def __init__(self, values, prefabs, rows, root, entries, slots, scene):
        self.root, self.entries, self.slots, self.spots = root, entries, slots, {}
        self.values, self.prefabs, self.rows, self.scene = values, prefabs, rows, scene
        self.order = {name: i for i, name in enumerate(values)}
        self.made, self.source, self.buttons, self.particles = {}, [], set(), False
        self.spawned, self.painted, self.sized = [], {}, {}

    def value(self, name, at):
        require(isinstance(name, str) and name in self.order, f"{at}: unknown value {name}")
        return self.order[name]

    def prefab(self, ident, at):
        """The definition of a prefab. It may spawn others, itself too."""
        require(isinstance(ident, str) and ident in self.prefabs, f"{at}: unknown prefab {ident}")
        if ident not in self.made:
            require(len(self.rows[ident]) == 1, f"{at}: {ident} has {len(self.rows[ident])} objects. "
                    "What appears during the game is one object")
            self.made[ident] = name = f"made_{len(self.made)}"
            scene = self.scene(f"m{len(self.made)}", self.prefabs[ident])
            row = scene.object(0, self.rows[ident][0])
            self.source += [*scene.source, f"const Definition {name} = {row};"]
            self.buttons |= scene.buttons
            self.particles |= scene.particles
            self.spawned += [m for m in scene.models if m not in self.spawned]
        return "&" + self.made[ident]

    def spot(self, scene, ident):
        """An object of any scene."""
        name = self.spots.setdefault((scene, ident), f"spot_{len(self.spots)}")
        return "&" + name

    def model(self, entry, percent):
        """The C++ name of a model at a size. Its own size is in assets.h already."""
        key = entry["name"], percent
        if key not in self.sized:
            name = entry["name"] if percent == 100 else f"{entry['name']}_at{percent}"
            root, entries = self.root, self.entries
            textures = {n for n, e in entries.items() if e["type"] == "texture"}
            if percent != 100:
                self.source += obj3d.model(local(root, root / entry["file"]), entry, name, textures, percent)
            used = {m.get("texture") for m in entry.get("materials", {}).values()} - {None}
            self.painted["&" + name] = sorted("&" + t for t in used)
            self.sized[key] = name
        return self.sized[key]


def numbers(values):
    require(isinstance(values, dict) and len(values) <= 256, "invalid values of the game")
    for name, spec in values.items():
        require(re.fullmatch(NAME, name) and len(name) <= 31 and isinstance(spec, dict) and set(spec) == {"start", "save"}
                and whole(spec["start"], -2147483648, 2147483647) and type(spec["save"]) is bool, f"invalid value {name}")
    require(sum(spec["save"] for spec in values.values()) <= 64, "at most 64 values are saved")
    return values


def compile_graph(root, studio, out):
    settings = studio["runtime"]
    require(isinstance(settings, dict) and set(settings) <= {"scripts", "spare", "metrics", "values"}
            and type(settings.get("metrics", False)) is bool, "invalid runtime configuration")
    require(set(studio) == {"schema", "start", "assets", "runtime"}, "invalid studio.json fields")
    require(type(studio["schema"]) is int and studio["schema"] == 1, "unsupported schema")
    spare = settings.get("spare", 0)
    require(whole(spare, 0, 65535), "invalid spare capacity")
    ids = set()

    def register(ident):
        require(isinstance(ident, str) and re.fullmatch(NAME, ident) and ident not in ids, f"invalid or duplicate ID {ident}")
        ids.add(ident)

    scenes, prefabs = {}, {}
    for folder, kind, dest in (("scenes", "scene", scenes), ("prefabs", "prefab", prefabs)):
        for path in sorted((root / folder).rglob(f"*.{kind}.json")):
            doc = load(local(root, path))
            require(type(doc["schema"]) is int and doc["schema"] == 1, f"{path}: unsupported schema")
            require(set(doc) == {"schema", "id", "name", "objects"} and isinstance(doc["name"], str)
                    and isinstance(doc["objects"], list), f"{path}: invalid document")
            register(doc["id"])
            dest[doc["id"]] = doc
            for obj in doc["objects"]:
                require(set(obj) <= {"id", "name", "components", "parent", "prefab", "overrides", "visible"}
                        and type(obj.get("visible", True)) is bool and isinstance(obj.get("overrides", {}), dict)
                        and ("prefab" in obj or "overrides" not in obj)
                        and isinstance(obj["name"], str) and isinstance(obj["components"], list),
                        f"{path}: invalid object")
                register(obj["id"])
                for c in obj["components"]:
                    register(c["id"])
                    shape(c, kind)
    rows = {ident: list(flatten(doc, prefabs)) for ident, doc in {**prefabs, **scenes}.items()}
    for row in (row for found in rows.values() for row in found):
        for part in row.parts:
            shape(part.data, "scene")  # again with the values of the instance
    order = {ident: i for i, ident in enumerate(scenes)}
    require(studio["start"] in order and len(order) <= 32767, "invalid start or scene count")
    assets = Assets(root, studio["assets"], register)

    header = ["#pragma once", "#include <arclet/scene.h>", "namespace game_scripts {"]
    scripts = settings.get("scripts", {})
    types = set()
    for path, spec in scripts.items():
        require(path.startswith("scripts/") and path.endswith(".cpp") and ".." not in path.split("/")
                and "\\" not in path, "invalid script source")
        local(root, root / path)
        require(set(spec) == {"type", "fields"}, "invalid script registration")
        name = symbol(spec["type"])
        require(name not in types, "duplicate script type")
        types.add(name)
        header.append(f"extern const arc::scene::Behaviour {name};")
        for field, kind in spec["fields"].items():
            symbol(field)
            require(kind in KINDS, f"{path}: unknown type of field {field}")
    header.append("}")

    source = ['#include "scene_data.h"', "#include <stdio.h>"]
    if assets.entries:
        source.append('#include "assets.h"')
    # In the simulator Studio sees and changes a running game.
    source += ["#ifdef ARCLET_SIM_SCENE", "#include <arclet/detail/scene_inspect.h>", "#endif",
               "namespace {", "using namespace arc::scene;"]
    slots = {ident: {name: j for j, row in enumerate(rows[ident]) for name in row.names} for ident in scenes}
    values = numbers(settings.get("values", {}))
    levels, tables, buttons = [], [], set()
    game = Game(values, prefabs, rows, root, assets.entries, slots, lambda number, doc: Scene(number, doc, rows[doc["id"]], slots, order, scripts, assets, game))
    compiled = [Scene(order[ident], doc, rows[ident], slots, order, scripts, assets, game) for ident, doc in scenes.items()]
    # First everything that may appear, then the scenes: they need to know whether it has particles.
    tables = [([scene.object(j, row) for j, row in enumerate(scene.rows)], scene) for scene in compiled]
    if game.made and "spare" not in settings:
        spare = 16  # room for what appears, when the author did not choose
    source += [f"extern const Definition {name};" for name in game.made.values()]
    source += [f"const Spot {name} = {{{text(scene)},{text(ident)}}};" for (scene, ident), name in game.spots.items()] + game.source
    for actors, scene in tables:
        require(len(scene.rows) + spare <= 32767, "too many actors")
        levels.append(scene.compile(actors))
        source += scene.source
        buttons |= scene.buttons
    buttons |= game.buttons
    deep = any(scene.deep for scene in compiled)
    if deep:
        meta = load(root / "game.json") if (root / "game.json").exists() else {}
        features = [f for k in ("requires", "uses") for f in meta.get(k, {}).get("features", [])]
        require("3d" in features and meta.get("display") == ["color"],
                'game.json: a game with 3D scenes needs "display": ["color"] and "requires": {"features": ["3d"]}')
        source.insert(0, "#include <arclet/scene3d.h>")
    source.append("const Level levels[] = {" + ",\n".join(levels) + "};\n}")
    source += ['extern "C" int game_main(const ArcSys *sys) {', # The 3D view is 160 x 120 with every colour.
               "if (arc::openCanvas(160,120,160,120,1u<<ARC_CANVAS_INDEX8)!=0) return 1;" if deep else "if (arc::openCanvas()!=0) return 1;",
               "arc::frameRate(30);", "const bool mono=arc::monoPanel();",
               f"arc::scene::World world{{levels,{len(order)},{spare}}};"]
    if deep:
        source.append("world.engine3=&arc::scene::space3::engine;")
    if values:
        source += ["static const arc::scene::Value names[] = {" + ",".join(
            f"{{{text(name)},{number(spec['start'])},{flag(spec['save'])}}}" for name, spec in values.items()) + "};",
            f"static int numbers[{len(values)}];", f"world.begin(names,numbers,{len(values)});"]
    if assets.palette:
        source.append(f"sys->gfx->palette(0,{assets.palette[-1]}_count,{assets.palette[-1]});")
    source += [f"ARCLET_MARK_BUTTONS(ARC_BTN_{b.upper()});" for b in sorted(buttons)]
    source += [f"world.pending={order[studio['start']]};", "while (arc::running()) {",
               "if (world.ready()) {", "const auto start=sys->core->micros();",
               "if (!world.load(world.pending,world.nextCarry,world.nextArrival)) return 2;"]
    if settings.get("metrics"):
        source += ["const auto us=sys->core->micros()-start;", "ArcMemoryStats mem{}; sys->memory->stats(&mem);",
                   'char msg[128]; snprintf(msg,sizeof msg,"SCENE %s us=%u used=%u peak=%u",world.level->id,'
                   "unsigned(us),unsigned(mem.internal.used),unsigned(mem.internal.peak)); sys->core->log(msg);"]
    else:
        source.append("(void)start;")
    source += ["}", "const auto dt=arc::nextFrame();", "#ifdef ARCLET_SIM_SCENE", "arc::scene::change(world);", "#endif",
               "world.frame(dt,sys->input->pressed(),mono);",
               "#ifdef ARCLET_SIM_SCENE", "arc::scene::inspect(world);", "#endif", "}", "world.unload();", "world.save();", "return 0;", "}"]
    (out / "scene_data.h").write_text("\n".join(header)+"\n", encoding="utf-8")
    (out / "scene_data.cpp").write_text("\n".join(source)+"\n", encoding="utf-8")
    return [str(out / "scene_data.cpp"), *[str(local(root, f)) for f in sorted((root / "scripts").rglob("*.cpp"))]]


def entry_point(root):
    """The source with the game's own game_main."""
    for path in sorted(root.rglob("*")):
        inside = path.relative_to(root)
        if (path.suffix.lower() not in (".c", ".cpp", ".cc", ".cxx") or inside.parts[0] in ("build", "dist", "studio")
                or any(p.startswith(".") for p in inside.parts) or path.is_symlink() or not path.is_file()):
            continue
        # Comments may talk about it.
        text = re.sub(r"//[^\n]*|/\*.*?\*/", "", path.read_text(encoding="utf-8", errors="replace"), flags=re.S)
        if re.search(r"\bgame_main\s*\(", text):
            return inside.as_posix()
    return None


def prepare(project, output):
    root, out = Path(project).resolve(), Path(output)
    path = root / "studio.json"
    if not path.exists():
        return []
    studio = load(local(root, path))
    # A game is made of scenes or of its own code. With both, one would silently win.
    if own := entry_point(root):
        raise ValueError(f"studio.json: a game is made of scenes or of its own code, not both, and {own} has game_main. "
                         "To keep the code, remove studio.json and scenes. To use scenes, move the behaviour into "
                         "scripts and remove game_main")
    if not isinstance(studio, dict) or "runtime" not in studio:
        raise ValueError("studio.json: missing runtime")
    try:
        return compile_graph(root, studio, out)
    except (AttributeError, KeyError, TypeError, RecursionError) as exc:
        raise ValueError(f"Invalid scene graph: {exc}") from exc

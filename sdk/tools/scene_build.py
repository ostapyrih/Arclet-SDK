"""Compile Studio schema 1 to immutable tables shared by native and host builds."""
import json
from pathlib import Path
import re


def require(ok, message):
    if not ok:
        raise ValueError(f"scene: {message}")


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


def flatten(doc, prefabs, prefix="", offset=(0, 0), ancestors=(), shown=True):
    require(doc["id"] not in ancestors, "recursive prefab")
    objects = {o["id"]: o for o in doc["objects"]}
    for obj in objects.values():
        x, y = offset
        visible = shown
        parent, seen = obj, set()
        while True:
            require(parent["id"] not in seen, "parent cycle")
            seen.add(parent["id"])
            visible = visible and parent.get("visible", True)
            for c in parent["components"]:
                if c["type"] == "Position2D":
                    x += c["x"]
                    y += c["y"]
            if "parent" not in parent:
                break
            require(parent["parent"] in objects, "missing parent")
            parent = objects[parent["parent"]]
        require(-32768 <= x <= 32767 and -32768 <= y <= 32767, "position outside int16")
        yield prefix, obj, x, y, visible
        if "prefab" in obj:
            require(obj["prefab"] in prefabs, "unknown prefab")
            yield from flatten(prefabs[obj["prefab"]], prefabs, prefix + obj["id"] + ".",
                               (x, y), ancestors + (doc["id"],), visible)


def compile_graph(root, studio, out):
    settings = studio["runtime"]
    require(isinstance(settings, dict) and set(settings) <= {"scripts", "spare", "metrics"}
            and type(settings.get("metrics", False)) is bool, "invalid runtime configuration")
    require(set(studio) == {"schema", "start", "assets", "runtime"}, "invalid studio.json fields")
    require(type(studio["schema"]) is int and studio["schema"] == 1, "unsupported schema")
    spare = settings.get("spare", 0)
    require(type(spare) is int and 0 <= spare <= 65535, "invalid spare capacity")
    ids = set()
    def register(ident):
        require(isinstance(ident, str) and re.fullmatch("[a-zA-Z_][a-zA-Z_0-9-]*", ident)
                and ident not in ids, f"invalid or duplicate ID {ident}")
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
                require(set(obj) <= {"id", "name", "components", "parent", "prefab", "visible"}
                        and type(obj.get("visible", True)) is bool
                        and isinstance(obj["name"], str) and isinstance(obj["components"], list),
                        f"{path}: invalid object")
                register(obj["id"])
                for single in ("Sprite", "Script"):
                    require(sum(c["type"] == single for c in obj["components"]) <= 1,
                            f"{obj['id']}: multiple {single} components")
                for c in obj["components"]:
                    register(c["id"])
                    allowed = {"Position2D": {"x", "y"}, "Transition": {"button", "target"},
                               "Sprite": {"asset"}, "Script": {"source", "values"}}
                    require(c["type"] in allowed and set(c) <= {"id", "type"} | allowed[c["type"]],
                            f"{c['id']}: invalid component fields")
                    if c["type"] == "Position2D":
                        require(all(type(c[k]) is int for k in ("x", "y")), "expected integer coordinates")
                    elif c["type"] == "Transition":
                        require(kind == "scene", "transition inside prefab")
                    else:
                        require(c["type"] in ("Script", "Sprite"), "unknown component")
    for prefab in prefabs.values():
        for _ in flatten(prefab, prefabs):
            pass
    order = list(scenes)
    require(studio["start"] in order and len(order) <= 65535, "invalid start or scene count")
    assets = load(root / "assets.json") if (root / "assets.json").exists() else []
    names = {a["name"]: a["type"] for a in assets}
    require(len(names) == len(assets), "duplicate asset name")
    for key, name in studio["assets"].items():
        register(key)
        require(names.get(symbol(name)) in ("sprite", "image"), "missing graphic")
    palette = [symbol(a["name"]) for a in assets if a["type"] == "palette"]
    source = ['#include "scene_data.h"', '#include <stdio.h>']
    if assets:
        source.append('#include "assets.h"')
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
            require(kind in ("int", "bool", "object"), "unknown field type")
    header.append("}")
    source += ["namespace {", "using namespace arc::scene;"]
    levels = []
    buttons = set()
    for i, doc in enumerate(scenes.values()):
        rows = list(flatten(doc, prefabs))
        require(len(rows) + spare <= 65535, "too many actors")
        slots = {prefix + obj["id"]: j for j, (prefix, obj, *_) in enumerate(rows)}
        actors, routes = [], {}
        for j, (prefix, obj, x, y, visible) in enumerate(rows):
            ident = prefix + obj["id"]
            script = color = mono = fields = "nullptr"
            values = []
            for c in obj["components"]:
                if c["type"] == "Transition":
                    b = c["button"]
                    target = c["target"]
                    require(b in ("a", "b", "up", "down", "left", "right") and b not in routes
                            and target in scenes, f"{ident}: invalid transition")
                    routes[b] = order.index(target)
                    buttons.add(b)
                elif c["type"] == "Sprite":
                    require(color == "nullptr", f"{ident}: multiple sprites")
                    name = studio["assets"][c["asset"]]
                    if names[name] == "sprite":
                        color = mono = "&" + name
                    else:
                        color, mono = "&" + name + "_color", "&" + name + "_mono"
                elif c["type"] == "Script":
                    require(script == "nullptr" and c["source"] in scripts, f"{ident}: unregistered or duplicate script")
                    spec = scripts[c["source"]]
                    script = "&game_scripts::" + spec["type"]
                    params = c.get("values", {})
                    require(params.keys() == spec["fields"].keys(), f"{ident}: script fields mismatch")
                    for name, kind in spec["fields"].items():
                        value = params[name]
                        if kind == "object":
                            require(isinstance(value, str) and "." not in value and prefix + value in slots, f"{ident}.{name}: unknown object")
                            value = slots[prefix + value]
                        else:
                            require(type(value) is (int if kind == "int" else bool) and
                                    -2147483648 <= value <= 2147483647, f"{ident}.{name}: expected {kind}")
                        values.append(f'{{"{name}",{int(value)},Kind::{kind.title()}}}')
                    if values:
                        fields = f"fields_{i}_{j}"
                        source.append(f"const Field {fields}[] = {{" + ",".join(values) + "};")
            actors.append(f'{{"{ident}",{script},{fields},{color},{mono},{x},{y},{len(values)},{str(visible).lower()}}}')
        if actors:
            source.append(f"const Definition objects_{i}[] = {{" + ",\n".join(actors) + "};")
        if routes:
            code = ",".join(f"{{ARC_BTN_{b.upper()},{target}}}" for b, target in routes.items())
            source.append(f"const Route routes_{i}[] = {{{code}}};")
        table = f"objects_{i}" if actors else "nullptr"
        route = f"routes_{i}" if routes else "nullptr"
        levels.append(f'{{"{doc["id"]}",{table},{route},{len(actors)},{len(routes)}}}')
    source.append("const Level levels[] = {" + ",\n".join(levels) + "};\n}")
    source += ['extern "C" int game_main(const ArcSys *sys) {', 'if (arc::openCanvas()!=0) return 1;',
               'arc::frameRate(30);', 'const bool mono=arc::monoPanel();',
               f'arc::scene::World world{{levels,{len(order)},{spare}}};']
    if palette:
        source.append(f'sys->gfx->palette(0,{palette[-1]}_count,{palette[-1]});')
    for b in sorted(buttons):
        source.append(f'ARCLET_MARK_BUTTONS(ARC_BTN_{b.upper()});')
    source += [f'world.pending={order.index(studio["start"])};', 'while (arc::running()) {',
               'if (world.pending>=0) {', 'const auto start=sys->core->micros();',
               'if (!world.load(world.pending,world.nextCarry)) return 2;']
    if settings.get("metrics"):
        source += ['const auto us=sys->core->micros()-start;', 'ArcMemoryStats mem{}; sys->memory->stats(&mem);',
                   'char msg[128]; snprintf(msg,sizeof msg,"SCENE %s us=%u used=%u peak=%u",world.level->id,'
                   'unsigned(us),unsigned(mem.internal.used),unsigned(mem.internal.peak)); sys->core->log(msg);']
    else:
        source.append('(void)start;')
    source += ['}', 'const auto dt=arc::nextFrame();', 'world.frame(dt,sys->input->pressed(),mono);',
               '}', 'world.unload();', 'return 0;', '}']
    (out / "scene_data.h").write_text("\n".join(header)+"\n", encoding="utf-8")
    (out / "scene_data.cpp").write_text("\n".join(source)+"\n", encoding="utf-8")
    return [str(out / "scene_data.cpp"), *[str(local(root, f)) for f in sorted((root / "scripts").rglob("*.cpp"))]]


def prepare(project, output):
    root, out = Path(project).resolve(), Path(output)
    path = root / "studio.json"
    if not path.exists():
        return []
    studio = load(local(root, path))
    if "runtime" not in studio:
        return []
    try:
        return compile_graph(root, studio, out)
    except (AttributeError, KeyError, TypeError, RecursionError) as exc:
        raise ValueError(f"Invalid scene graph: {exc}") from exc

#!/usr/bin/env python3
"""Offline OBJ → an Arclet 3D mesh header (arclet/r3d.h). No runtime parser or dependencies."""
import argparse
import json
import math
from pathlib import Path
import re


def checked(value, lower, upper, label):
    if not lower <= value <= upper:
        raise ValueError(f"{label} out of range ({lower}..{upper}): {value}")
    return value


def signed(v):
    return checked(round(v), -32768, 32767, "quantized value")


def ppm(path):
    # Auditable, deterministic ASCII PPM (P3). External converters can
    # produce P3 from PNG/JPEG; Arclet doesn't decode them at runtime.
    tokens = re.sub(r"#[^\n]*", "", path.read_text()).split()
    if len(tokens) < 4 or tokens[0] != "P3":
        raise ValueError(f"{path}: expected P3 PPM")
    w, h, maximum = map(int, tokens[1:4])
    checked(w, 1, 1024, "width")
    checked(h, 1, 1024, "height")
    checked(maximum, 1, 65535, "PPM maximum")
    if len(tokens) != 4 + w*h*3:
        raise ValueError(f"{path}: wrong PPM pixel count")
    values = [checked(int(x), 0, maximum, "sample") for x in tokens[4:]]
    pixels = [
        ((r*31 + maximum//2)//maximum << 11) |
        ((g*63 + maximum//2)//maximum << 5) |
        ((b*31 + maximum//2)//maximum)
        for r, g, b in zip(values[::3], values[1::3], values[2::3])
    ]
    return w, h, pixels


def read_obj(path, scale, materials=None, mirror=False):
    """Vertices, triangles and material names. `mirror` turns the right-handed space of 3D editors
    into the left-handed one of Arclet, so that a model does not come out as in a mirror."""
    side = -1 if mirror else 1
    pos, uv, norms, vertices, faces, used = [], [], [], [], [], []
    indexed = {}
    mat = "default"

    def resolve(text, pool):
        i = int(text)
        if i == 0:
            raise ValueError("OBJ index zero")
        return checked(i-1 if i > 0 else len(pool)+i, 0, len(pool)-1, "OBJ index")

    for line_no, line in enumerate(path.read_text().splitlines(), 1):
        words = line.partition("#")[0].split()
        if not words:
            continue
        op, *args = words
        try:
            if op == "v":
                if len(args) not in (3, 4, 6):  # some editors add a weight or a colour
                    raise ValueError("expected three position coordinates")
                x, y, z = (float(v)*scale for v in args[:3])
                pos.append((signed(side*x), signed(y), signed(z)))
            elif op == "vt":
                if len(args) not in (2, 3):
                    raise ValueError("expected 2D texture UV")
                u, v = map(float, args[:2])
                uv.append((signed(1024*u), signed(1024*(1-v))))
            elif op == "vn":
                if len(args) != 3:
                    raise ValueError("expected three normal coordinates")
                n = tuple(map(float, args))
                length = math.hypot(*n)
                if not math.isfinite(length):
                    raise ValueError("invalid normal")
                n = side*n[0], *n[1:]
                norms.append(tuple(signed(1024*x/length) if length else 0 for x in n))
            elif op == "usemtl":
                mat = " ".join(args)
            elif op == "f":
                if len(args) < 3:
                    raise ValueError("a face needs three corners")
                if mat not in used:
                    used.append(mat)
                row = []
                for item in args:
                    fields = item.split("/")
                    if len(fields) > 3 or not fields[0]:
                        raise ValueError(f"invalid OBJ vertex: {item}")
                    v, t, n = fields + [""]*(3-len(fields))
                    key = (resolve(v, pos), resolve(t, uv) if t else -1, resolve(n, norms) if n else -1)
                    if key not in indexed:
                        indexed[key] = len(vertices)
                        p = pos[key[0]]
                        tex = uv[key[1]] if t else (0, 0)
                        normal = norms[key[2]] if n else (0, 0, 0)
                        vertices.append((p, tex, normal))
                    row.append(indexed[key])
                # A polygon becomes triangles around its first corner.
                for b, c in zip(row[1:], row[2:]):
                    faces.append((row[0], c, b, used.index(mat)) if mirror else (row[0], b, c, used.index(mat)))
            elif op not in ("mtllib", "o", "g", "s", "l", "p", "vp"):
                raise ValueError(f"unsupported OBJ statement: {op}")
        except (ValueError, OverflowError) as err:
            raise ValueError(f"{path}:{line_no}: {err}") from err
    checked(len(vertices), 1, 65535, "vertex count")
    checked(len(faces), 1, 65535, "face count")
    missing = set(used) - materials.keys() - {"default"} if materials is not None else ()
    if missing:
        raise ValueError("undefined materials: " + ", ".join(sorted(missing)))
    return vertices, faces, used


def header(path, namespace, scale=1, config=None):
    if (not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_]*", namespace)
            or not math.isfinite(scale) or scale <= 0):
        raise ValueError("expected a safe C++ namespace and positive scale")
    materials = json.loads(config.read_text()) if config else {}
    if not isinstance(materials, dict):
        raise ValueError("materials JSON must be an object")
    vertices, faces, names = read_obj(path, scale, materials)
    out = ["// Generated by obj3d.py; edit the source asset, not this file.",
           "#pragma once", "#include <arclet/r3d.h>", f"namespace {namespace} {{",
           "using namespace arc::r3d;", ""]
    shades = {"Unlit": "ARC_SHADE_UNLIT", "Flat": "ARC_SHADE_FLAT", "Gouraud": "ARC_SHADE_GOURAUD",
              "Phong": "ARC_SHADE_PHONG"}
    colors, textures = [], []
    for i, mat in enumerate(names):
        props = materials.get(mat, {})
        if not isinstance(props, dict) or set(props) - {"color", "ppm", "shading"}:
            raise ValueError(f"invalid material: {mat}")
        color = props.get("color", "0xffff")
        c = checked(int(str(color), 0), 0, 65535, "RGB565 color")
        shading = props.get("shading", "Flat")
        if shading not in shades:
            raise ValueError(f"unknown shading: {shading}")
        if "ppm" in props:
            w, h, data = ppm(config.parent / props["ppm"])
            out.append(f"inline constexpr uint16_t pixels{i}[] = {{")
            for j in range(0, len(data), 12):
                out.append("  " + ", ".join(f"0x{x:04x}" for x in data[j:j+12]) + ",")
            out += ["};", f"inline constexpr Texture texture{i}{{pixels{i}, {w}, {h}}};"]
            textures.append(i)
        colors.append(f"  {{0x{c:04x}, {shades[shading]}}},")
    out += ["inline Material materials[] = {", *colors, "};",
            "inline constexpr Vertex vertices[] = {"]
    for (x,y,z), (u,v), (nx,ny,nz) in vertices:
        out.append(f"  {{{{{x}, {y}, {z}}}, {u}, {v}, {{{nx}, {ny}, {nz}}}}},")
    out += ["};", "inline constexpr Face faces[] = {"]
    out += ["  {" + ", ".join(map(str, f)) + "}," for f in faces]
    out += ["};", "// Registers the textures and the mesh: the mesh handle, or ARC_GFX_E* (negative).",
            "inline int32_t load() {"]
    for i in textures:
        out += [f"  const int32_t t{i} = texture(texture{i});", f"  if (t{i} < 0) return t{i};",
                f"  materials[{i}].texture = t{i};"]
    out += ["  Mesh m{};", "  m.vertices = vertices, m.faces = faces, m.materials = materials;",
            f"  m.vertex_count = {len(vertices)}, m.face_count = {len(faces)}, m.material_count = {len(colors)};",
            "  return mesh(m);", "}", f"}}  // namespace {namespace}", ""]
    return "\n".join(out)


SHADES = ("unlit", "flat", "gouraud", "phong")
MATERIAL = {"color": "#ffffff", "texture": None, "shading": "flat", "alpha": 255, "glow": False, "back": True}


def material(name, props):
    """One material of a model asset with all its fields."""
    if not isinstance(props, dict) or set(props) - MATERIAL.keys():
        raise ValueError(f"material {name}: expected only " + ", ".join(MATERIAL))
    m = {**MATERIAL, **props}
    if not isinstance(m["color"], str) or not re.fullmatch("#[0-9a-fA-F]{6}", m["color"]):
        raise ValueError(f"material {name}: a colour is #rrggbb")
    if m["shading"] not in SHADES:
        raise ValueError(f"material {name}: shading is one of " + ", ".join(SHADES))
    if type(m["alpha"]) is not int or not 0 <= m["alpha"] <= 255 or any(type(m[k]) is not bool for k in ("glow", "back")):
        raise ValueError(f"material {name}: invalid alpha, glow or back")
    return m


def model(path, entry, name, textures, percent=100):
    """The C++ of a model asset, at `percent` of its size."""
    scale, given = entry.get("scale", 1), entry.get("materials", {})
    if type(scale) not in (int, float) or not math.isfinite(scale) or not 0 < scale <= 10000:
        raise ValueError(f"{name}: scale is a number above 0")
    if not isinstance(given, dict):
        raise ValueError(f"{name}: materials are an object by name")
    vertices, faces, names = read_obj(path, scale * percent / 100, mirror=True)
    rows, pictures = [], []
    for i, n in enumerate(names):
        m = material(n, given.get(n, {}))
        if m["texture"] is not None and m["texture"] not in textures:
            raise ValueError(f"{name}: material {n}: no texture {m['texture']}")
        pictures.append("nullptr" if m["texture"] is None else "&" + m["texture"])
        rgb = int(m["color"][1:], 16)
        color = (rgb >> 19 & 31) << 11 | (rgb >> 10 & 63) << 5 | (rgb >> 3 & 31)
        shine = ("75,24" if m["shading"] == "phong" else "0,0")
        # The driver keeps the winding of the file; `back` draws both sides of a face.
        rows.append(f"{{{color:#06x},{SHADES.index(m['shading'])},{int(m['glow'])},{0 if m['back'] else 1},{m['alpha']},0,{shine}}}")
    out = [f"// materials of {name}: {json.dumps(names)}",
        f"static const ArcVertex3 {name}_vertices[] = {{" + ",".join(
        f"{{{{{x},{y},{z}}},{u},{v},{{{a},{b},{c}}}}}" for (x, y, z), (u, v), (a, b, c) in vertices) + "};",
        f"static const ArcFace3 {name}_faces[] = {{" + ",".join("{" + ",".join(map(str, f)) + "}" for f in faces) + "};",
        f"static const ArcMaterial3 {name}_materials[] = {{" + ",".join(rows) + "};",
        f"static const ArcTexture3 *const {name}_textures[] = {{" + ",".join(pictures) + "};",
        f"static const arc::r3d::Model {name} = {{{name}_vertices, {name}_faces, {name}_materials, {name}_textures, "
        f"{len(vertices)}, {len(faces)}, {len(rows)}}};"]
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("obj", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--namespace", default="mesh_asset")
    parser.add_argument("--scale", type=float, default=1)
    parser.add_argument("--materials", type=Path, help="JSON usemtl→{color, ppm, shading} mapping")
    args = parser.parse_args()
    try:
        args.output.write_text(header(args.obj, args.namespace, args.scale, args.materials))
    except (OSError, ValueError, TypeError) as err:
        parser.exit(1, f"obj3d: {err}\n")


if __name__ == "__main__":
    main()

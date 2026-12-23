#!/usr/bin/env python3
"""Asset converter: games/<id>/assets.json -> one C header with every asset.

    arcasset.py games/<id> <out/assets.h>

assets.json is a list; each entry has a "type" and a "name" (the C identifier):

  {"type": "palette", "name": "pal", "file": "pal.png"}
        every distinct colour of the image in reading order -> const uint16_t pal[] (RGB565)
        and pal_count. Without a palette entry, sprites use the system default palette.
  {"type": "sprite", "name": "hero", "file": "hero.png", "frame": [16, 16], "bpp": 4}
        a sheet of frames (left to right, then down) -> const ArcSprite hero.
        Pixels with alpha < 128 become transparent (index "transparent", default 0).
        A colour that is not in the palette is a warning and goes to the nearest one.
        Also const ArcSprite hero_mono for a one-colour screen: solid black and white, split where
        the picture has the most contrast. "mono_threshold": 1-255 sets the split, "mono_dither": true
        draws the shades between with dots, "mono_file" is a picture of the same size drawn for Mono.
  {"type": "image", "name": "portrait", "file": "pilot.png", "size": [44, 46],
   "mono_size": [28, 28], "fit": "contain"}
        compile both Color and Mono sprites into an arc::game_ui::Image at display sizes.
        See sdk/docs/en/game-ui.md for the palette and Mono override options.
  {"type": "tilemap", "name": "level1", "tiles": "tiles_sprite_name", "file": "level1.csv"}
        CSV of tile numbers (-1 = empty) -> const ArcTilemap level1
  {"type": "texture", "name": "crate", "file": "crate.png", "smooth": false, "clamp": false}
        a picture for models -> const ArcTexture3 crate. Pixels with alpha < 128 are holes
  {"type": "model", "name": "box", "file": "box.obj", "scale": 16,
   "materials": {"Wood": {"texture": "crate", "color": "#ffffff", "shading": "flat"}}}
        a Wavefront OBJ -> const arc::r3d::Model box. See sdk/docs/en/3d.md
  {"type": "font", "name": "big", "file": "big.txt" | "big.bdf"}     -> const ArcFont big
        (text art format: see engine/fonts/main_5x7.txt; BDF from any pixel-font editor)
  {"type": "sample", "name": "boom", "file": "boom.wav", "loop": false}
        8/16-bit PCM WAV -> const ArcSample boom (int8). "stereo": true keeps left and
        right (twice the size); otherwise both are mixed into one
  {"type": "song", "name": "theme", "file": "theme.song"}         -> const ArcSong theme
  {"type": "strings", "name": "text", "file": "strings.json"}
        {"en": {"start": "Start"}, "uk": {"start": "Почати"}} -> const ArcStrings text and
        enum TEXT_START...; a missing translation falls back to English (with a warning).

Song format (theme.song), one row per line, channels separated by '|':
    tempo 120          # ms per row
    channels 2
    loop 0             # loop row, omit = no loop
    sample 1 boom      # channel 1 may play sample asset "boom" (wave S)
    C-4 A Q | C-3 8 T  # note, volume 0-F, wave Q=square T=triangle N=noise S=sample
    ... | ...          # '...' keeps the note, '===' releases it
"""
import json
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import arcfont  # noqa: E402

WARNINGS = []


def warn(msg):
    WARNINGS.append(msg)
    print(f"arcasset: warning: {msg}", file=sys.stderr)


def die(msg):
    sys.exit(f"arcasset: error: {msg}")


# ---------------------------------------------------------------- PNG reader
def read_png(path, *, max_pixels=None):
    """Returns (w, h, rows of (r, g, b, a)). 8-bit and paletted (1/2/4/8-bit) PNGs."""
    with open(path,"rb") as png:
        b = png.read() if max_pixels is None else png.read(8*1024*1024+1)
    if max_pixels is not None and len(b) > 8*1024*1024:
        die(f"{path}: image PNG exceeds 8 MiB")
    if b[:8] != b"\x89PNG\r\n\x1a\n":
        die(f"{path}: not a PNG")
    i, idat, plte, trns = 8, bytearray(), None, None
    w=h=0
    ended=False
    while i < len(b):
        if i+12 > len(b):
            die(f"{path}: truncated PNG chunk")
        n, = struct.unpack(">I", b[i:i + 4])
        if i+12+n > len(b):
            die(f"{path}: truncated PNG chunk")
        if i==8 and b[i+4:i+8]!=b"IHDR":
            die(f"{path}: PNG must start with IHDR")
        t, d = b[i + 4:i + 8], b[i + 8:i + 8 + n]
        if max_pixels is not None and zlib.crc32(t+d) != int.from_bytes(b[i+8+n:i+12+n],"big"):
            die(f"{path}: invalid PNG chunk checksum")
        if t == b"IHDR":
            if n!=13 or i!=8:
                die(f"{path}: invalid PNG header")
            w, h, depth, ctype, compression, filter_method, interlace = struct.unpack(">IIBBBBB", d)
            if not w or not h or compression or filter_method or (max_pixels is not None and w*h>max_pixels):
                die(f"{path}: invalid or oversized PNG")
        elif t == b"PLTE":
            plte = [tuple(d[j:j + 3]) for j in range(0, len(d), 3)]
        elif t == b"tRNS":
            trns = d
        elif t == b"IDAT":
            idat.extend(d)
        elif t == b"IEND":
            ended=True
            break
        i += 12 + n
    if not w or not h or not idat or not ended:
        die(f"{path}: incomplete PNG")
    if interlace:
        die(f"{path}: interlaced PNGs are not supported (save without interlacing)")
    chans = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(ctype)
    if not chans or (ctype == 3 and (depth not in (1,2,4,8) or not plte)):
        die(f"{path}: unsupported PNG color type or palette")
    if ctype != 3 and depth != 8:
        die(f"{path}: only 8-bit colour or paletted PNGs are supported")
    bpp_bits = chans * depth
    stride = (w * bpp_bits + 7) // 8
    unpack = zlib.decompressobj()
    expected = (stride+1)*h
    try:
        raw = unpack.decompress(idat,expected+1)
    except zlib.error:
        die(f"{path}: invalid PNG compressed pixels")
    if len(raw)!=expected or not unpack.eof or unpack.unused_data:
        die(f"{path}: PNG raster size does not match its header")
    if ctype in (0,2) and trns is not None:
        if len(trns) != chans*2:
            die(f"{path}: invalid PNG transparency key")
        key=struct.unpack(">"+"H"*chans,trns)
    else:
        key=None
    step = max(1, bpp_bits // 8)
    prev = bytearray(stride)
    rows = []
    for y in range(h):
        f = raw[y * (stride + 1)]
        if f > 4:
            die(f"{path}: unknown PNG row filter")
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - step] if x >= step else 0
            up = prev[x]
            c = prev[x - step] if x >= step else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + up) & 255
            elif f == 3:
                line[x] = (line[x] + (a + up) // 2) & 255
            elif f == 4:
                p = a + up - c
                pa, pb, pc = abs(p - a), abs(p - up), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else up if pb <= pc else c)) & 255
        prev = line
        px = []
        for x in range(w):
            if ctype == 3:
                bit = x * depth
                idx = (line[bit // 8] >> (8 - depth - bit % 8)) & ((1 << depth) - 1)
                if idx >= len(plte) or len(plte[idx])!=3:
                    die(f"{path}: invalid PNG palette index")
                r, g, bl = plte[idx]
                al = trns[idx] if trns and idx < len(trns) else 255
                px.append((r, g, bl, al))
            else:
                v = line[x * chans:(x + 1) * chans]
                if ctype == 0:
                    px.append((v[0],v[0],v[0],0 if tuple(v)==key else 255))
                elif ctype == 4:
                    px.append((v[0], v[0], v[0], v[1]))
                elif ctype == 2:
                    px.append((v[0],v[1],v[2],0 if tuple(v)==key else 255))
                else:
                    px.append(tuple(v))
        rows.append(px)
    return w, h, rows


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def default_palette():
    base = [(0, 0, 0), (29, 43, 83), (126, 37, 83), (0, 135, 81), (171, 82, 54), (95, 87, 79),
            (194, 195, 199), (255, 241, 232), (255, 0, 77), (255, 163, 0), (255, 236, 39), (0, 228, 54),
            (41, 173, 255), (131, 118, 156), (255, 119, 168), (255, 204, 170)]
    pal = list(base)
    for n in range(216):
        pal.append((n // 36 * 51, n // 6 % 6 * 51, n % 6 * 51))
    for i in range(24):
        v = i * 255 // 23
        pal.append((v, v, v))
    return pal


# ---------------------------------------------------------------- converters
class Ctx:
    def __init__(self, game_dir):
        self.dir = game_dir
        self.palette = default_palette()
        self.custom_palette = False
        self.out = []
        self.sprites = {}
        self.textures = set()

    def path(self, f):
        return os.path.join(self.dir, f)


def c_bytes(data):
    return ",".join(str(b) for b in data)


def conv_palette(ctx, a):
    w, h, rows = read_png(ctx.path(a["file"]))
    cols = []
    for row in rows:
        for r, g, b, al in row:
            if al >= 128 and (r, g, b) not in cols:
                cols.append((r, g, b))
    if len(cols) > 256:
        die(f"{a['file']}: {len(cols)} colours, a palette holds at most 256")
    ctx.palette, ctx.custom_palette = cols, True
    n = a["name"]
    ctx.out.append(f"static const uint16_t {n}[] = {{{','.join(hex(rgb565(*c)) for c in cols)}}};")
    ctx.out.append(f"static const uint32_t {n}_count = {len(cols)};  // sys->gfx_palette(0, {n}_count, {n})")


def model_palette(ctx, entries):
    """A game with models and no palette of its own gets one made for them."""
    import obj3d
    import palette3d
    pictures, used = {}, {}
    for a in entries:
        if a["type"] == "texture":
            colors = pictures[a["name"]] = {}
            for r, g, b, al in (p for row in read_png(ctx.path(a["file"]))[2] for p in row):
                if al >= 128:
                    colors[r, g, b] = colors.get((r, g, b), 0) + 1
    for a in entries:
        if a["type"] != "model":
            continue
        given = a.get("materials", {})
        for name, props in (given.items() if isinstance(given, dict) and given else [("default", {})]):
            try:
                m = obj3d.material(name, props)
            except ValueError as e:
                die(f"{a['name']}: {e}")
            used[m["texture"], m["color"]] = True
    sources = []
    for picture, color in used:
        tint = [int(color[i:i + 2], 16) for i in (1, 3, 5)]  # it multiplies the texture
        colors = {}
        for rgb, count in (pictures.get(picture) or {(255, 255, 255): 1}).items():
            rgb = tuple(c * t // 255 for c, t in zip(rgb, tint))
            colors[rgb] = colors.get(rgb, 0) + count
        sources.append(colors)
    base = default_palette()[:16]
    ctx.palette = base + palette3d.choose(sources, 239) + [base[0]]
    ctx.out.append("\n// The colours of the models in light and shade. 0-15 are the usual ones.\n"
                   f"static const uint16_t model_palette[] = {{{','.join(hex(rgb565(*c)) for c in ctx.palette)}}};\n"
                   "static const uint32_t model_palette_count = 256;")


def nearest(pal, c, limit):
    best, bi = None, 0
    for i, p in enumerate(pal[:limit]):
        d = (p[0] - c[0]) ** 2 * 3 + (p[1] - c[1]) ** 2 * 4 + (p[2] - c[2]) ** 2 * 2
        if best is None or d < best:
            best, bi = d, i
    return bi, best


def conv_sprite(ctx, a):
    w, h, rows = read_png(ctx.path(a["file"]))
    fw, fh = a.get("frame", [w, h])
    bpp = a.get("bpp", 4)
    if bpp not in (4, 8):
        die(f"{a['name']}: bpp must be 4 or 8")
    limit = 16 if bpp == 4 else 256
    transparent = a.get("transparent", 0)
    if w % fw or h % fh:
        die(f"{a['file']}: {w}x{h} is not a whole number of {fw}x{fh} frames")
    cache, misses = {}, set()
    data = bytearray()
    frames = 0
    for fy in range(0, h, fh):
        for fx in range(0, w, fw):
            frames += 1
            for y in range(fy, fy + fh):
                idx = []
                for x in range(fx, fx + fw):
                    r, g, b, al = rows[y][x]
                    if al < 128:
                        idx.append(transparent)
                        continue
                    if (r, g, b) not in cache:
                        i, d = nearest(ctx.palette, (r, g, b), limit)
                        if d:
                            misses.add((r, g, b))
                        if i == transparent:
                            warn(f"{a['file']}: colour #{r:02x}{g:02x}{b:02x} maps to the transparent index {transparent}")
                        cache[(r, g, b)] = i
                    idx.append(cache[(r, g, b)])
                if bpp == 8:
                    data += bytes(idx)
                else:
                    idx += [0] * (len(idx) & 1)
                    data += bytes((idx[i] << 4) | idx[i + 1] for i in range(0, len(idx), 2))
    if misses:
        shown = ", ".join(f"#{r:02x}{g:02x}{b:02x}" for r, g, b in sorted(misses)[:6])
        warn(f"{a['file']}: {len(misses)} colour(s) not in the {'first 16 entries of the ' if bpp == 4 else ''}"
             f"palette, nearest used: {shown}")
    n = a["name"]
    ctx.sprites[n] = (fw, fh, frames)
    ctx.out.append(f"static const uint8_t {n}_data[] = {{{c_bytes(data)}}};")
    ctx.out.append(f"static const ArcSprite {n} = {{{fw}, {fh}, {bpp}, {transparent}, {frames}, {n}_data}};")
    from arcimage import sprite
    try:
        sprite(ctx, a, (w, h, rows), read_png)
    except ValueError as e:
        die(f"{n}: {e}")


def conv_tilemap(ctx, a):
    tiles = a["tiles"]
    if tiles not in ctx.sprites:
        die(f"tilemap {a['name']}: sprite {tiles!r} must come earlier in assets.json")
    rows = [[int(v) for v in line.replace(";", ",").split(",") if v.strip()]
            for line in open(ctx.path(a["file"])) if line.strip() and not line.startswith("#")]
    cols = max(len(r) for r in rows)
    cells = []
    for r in rows:
        r = r + [-1] * (cols - len(r))
        for v in r:
            if v >= ctx.sprites[tiles][2]:
                warn(f"{a['file']}: tile {v} does not exist ({ctx.sprites[tiles][2]} tiles)")
            cells.append(255 if v < 0 else v)
    n = a["name"]
    ctx.out.append(f"static const uint8_t {n}_map[] = {{{c_bytes(cells)}}};")
    tw, th = ctx.sprites[tiles][0], ctx.sprites[tiles][1]
    # Draw it with arc::tilemap(tiles_sprite, map, x, y): the tiles are an image.
    ctx.out.append(f"static const ArcTilemap {n} = {{{cols}, {len(rows)}, {tw}, {th}, {n}_map}};")


def conv_font(ctx, a):
    p = ctx.path(a["file"])
    font = arcfont.parse_bdf(p, a["name"]) if p.endswith(".bdf") else arcfont.parse_art(p)
    ctx.out.append(arcfont.to_c(font, a["name"], static=True).rstrip())


def conv_sample(ctx, a):
    b = open(ctx.path(a["file"]), "rb").read()
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        die(f"{a['file']}: not a WAV file")
    i, fmt, pcm = 12, None, None
    while i < len(b):
        cid, n = b[i:i + 4], struct.unpack("<I", b[i + 4:i + 8])[0]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", b[i + 8:i + 24])
        elif cid == b"data":
            pcm = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    tag, ch, rate, _, _, bits = fmt
    if tag != 1 or bits not in (8, 16):
        die(f"{a['file']}: needs 8- or 16-bit PCM")
    if bits == 8:
        vals = [v - 128 for v in pcm]
    else:
        vals = [v >> 8 for v in struct.unpack(f"<{len(pcm) // 2}h", pcm)]
    if ch not in (1, 2):
        die(f"{a['file']}: needs one or two channels")
    stereo = a.get("stereo", False)
    if stereo and ch != 2:
        die(f"{a['file']}: \"stereo\" needs a WAV with two channels")
    vals = vals[:len(vals) // ch * ch]
    if ch == 2 and not stereo:
        vals = [(vals[j] + vals[j + 1]) // 2 for j in range(0, len(vals), 2)]
    width = 2 if stereo else 1  # values in a frame
    frames = len(vals) // width
    max_rate = a.get("max_rate", 11025)
    if rate > max_rate:  # keep samples short: drop to max_rate by picking samples
        k = rate / max_rate
        frames = int(frames / k)
        vals = [vals[int(j * k) * width + side] for j in range(frames) for side in range(width)]
        rate = max_rate
    n = a["name"]
    ctx.out.append(f"static const int8_t {n}_pcm[] = {{{','.join(str(max(-128, min(127, v))) for v in vals)}}};")
    ctx.out.append(f"static const ArcSample {n} = {{{n}_pcm, {frames}, {rate}, {1 if a.get('loop') else 0}, {width}}};")


NOTE = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
WAVES = {"Q": 0, "T": 1, "N": 2, "S": 3}


def parse_note(tok):
    if tok in ("...", ""):
        return 0
    if tok == "===":
        return 1
    semis = NOTE[tok[0].upper()] + (1 if tok[1] == "#" else -1 if tok[1] == "b" else 0)
    octave = int(tok[2:])
    midi = 12 * (octave + 1) + semis
    if not 12 <= midi <= 127:
        die(f"note {tok} out of range")
    return midi


def conv_song(ctx, a):
    tempo, channels, loop_row, samples, rows = 125, 1, None, {}, []
    for ln, line in enumerate(open(ctx.path(a["file"]), encoding="utf-8"), 1):
        line = line.split("#")[0].strip()
        if not line:
            continue
        w = line.split()
        if w[0] == "tempo":
            tempo = int(w[1])
        elif w[0] == "channels":
            channels = int(w[1])
        elif w[0] == "loop":
            loop_row = int(w[1])
        elif w[0] == "sample":
            samples[int(w[1])] = w[2]
        else:
            cells = [c.split() for c in line.split("|")]
            if len(cells) != channels:
                die(f"{a['file']}:{ln}: {len(cells)} channels, expected {channels}")
            row = []
            for c in cells:
                note = parse_note(c[0] if c else "...")
                vol = int(c[1], 16) if len(c) > 1 else 0
                wave = WAVES[c[2].upper()] if len(c) > 2 else 0
                row += [note, (vol << 4) | wave]
            rows.append(row)
    n = a["name"]
    ctx.out.append(f"static const uint8_t {n}_cells[] = {{{c_bytes(b for r in rows for b in r)}}};")
    smp = "nullptr"
    if samples:
        lst = ", ".join(f"&{samples[c]}" if c in samples else "nullptr" for c in range(channels))
        ctx.out.append(f"static const ArcSample *const {n}_samples[] = {{{lst}}};")
        smp = f"{n}_samples"
    ctx.out.append(f"static const ArcSong {n} = {{{channels}, {0 if loop_row is None else 1}, {tempo}, "
                   f"{len(rows)}, {loop_row or 0}, {n}_cells, {smp}}};")


def conv_strings(ctx, a):
    tables = json.load(open(ctx.path(a["file"]), encoding="utf-8"))
    if "en" not in tables:
        die(f"{a['file']}: English ('en') strings are required (they are the fallback)")
    ids = list(tables["en"])
    langs = ["en", "uk"]  # order of ARC_LANG_*
    vals = []
    for lang in langs:
        t = tables.get(lang, {})
        for k in ids:
            if k not in t:
                warn(f"{a['file']}: no '{lang}' text for '{k}', English is used")
            vals.append(t.get(k, tables["en"][k]))
        for k in t:
            if k not in tables["en"]:
                warn(f"{a['file']}: '{lang}' has '{k}', which English does not")
    n = a["name"]
    enum = ", ".join(f"{n.upper()}_{k.upper()} = {i}" for i, k in enumerate(ids))
    ctx.out.append(f"enum {{ {enum} }};")
    body = ",\n  ".join(json.dumps(v, ensure_ascii=False) for v in vals)
    ctx.out.append(f"static const char *const {n}_text[] = {{\n  {body}}};")
    ctx.out.append(f"static const ArcStrings {n} = {{{len(ids)}, {n}_text}};")


def conv_image(ctx, a):
    from arcimage import convert
    try:
        convert(ctx,a,read_png)
    except ValueError as e:
        die(f"{a.get('name','image')}: {e}")


def conv_texture(ctx, a):
    w, h, rows = read_png(ctx.path(a["file"]))
    if w > 256 or h > 256:
        die(f"{a['file']}: a texture is at most 256x256")
    hole, holes, pixels = 0xf81f, False, []
    for r, g, b, al in (p for row in rows for p in row):
        value = rgb565(r, g, b)
        if al < 128:
            holes, value = True, hole
        elif value == hole:
            value = 0xf81e
        pixels.append(value)
    if holes and a.get("smooth"):
        die(f"{a['file']}: a texture with holes cannot be smooth")
    flags = (1 if a.get("smooth") else 0) | (2 if a.get("clamp") else 0) | (4 if holes else 0)
    n = a["name"]
    ctx.textures.add(n)
    ctx.out.append(f"static const uint16_t {n}_pixels[] = {{{','.join(map(hex, pixels))}}};")
    ctx.out.append(f"static const ArcTexture3 {n} = {{{n}_pixels, {w}, {h}, {flags}, {hole if holes else 0}}};")


def conv_model(ctx, a):
    import obj3d
    from pathlib import Path
    try:
        ctx.out += obj3d.model(Path(ctx.path(a["file"])), a, a["name"], ctx.textures)
    except ValueError as e:
        die(str(e).replace(ctx.path(""), ""))


CONVERTERS = {"palette": conv_palette, "sprite": conv_sprite, "tilemap": conv_tilemap, "font": conv_font,
              "sample": conv_sample, "song": conv_song, "strings": conv_strings, "image": conv_image, "texture": conv_texture, "model": conv_model}


def build(game_dir, out_path):
    manifest = os.path.join(game_dir, "assets.json")
    ctx = Ctx(game_dir)
    with open(manifest,encoding="utf-8") as source:
        entries = json.load(source)
    WARNINGS.clear()
    if any(a["type"] == "model" for a in entries) and not any(a["type"] == "palette" for a in entries):
        model_palette(ctx, entries)
    # palettes first: sprites are matched against them; then what models are painted with
    for a in sorted(entries, key=lambda e: {"palette": 0, "texture": 1}.get(e["type"], 2)):
        if a["type"] not in CONVERTERS:
            die(f"unknown asset type {a['type']!r}")
        ctx.out.append(f"\n// {a['type']} {a['name']}" + (f" <- {a['file']}" if "file" in a else ""))
        CONVERTERS[a["type"]](ctx, a)
    headers = "#include <arclet/system_api.h>\n"
    if any(a["type"] == "image" for a in entries):
        headers += "#include <arclet/game_ui.h>\n"
    if any(a["type"] == "model" for a in entries):
        headers += "#include <arclet/r3d.h>\n"
    text = ("// Generated by sdk/tools/arcasset.py from assets.json. Do not edit.\n#pragma once\n"
            + headers + "\n".join(ctx.out) + "\n")
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    from pathlib import Path
    target=Path(out_path)
    if not target.exists() or target.read_text(encoding="utf-8") != text:
        target.write_text(text,encoding="utf-8")
    print(f"arcasset: {out_path}: {len(entries)} assets, {len(WARNINGS)} warning(s)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    build(sys.argv[1], sys.argv[2])

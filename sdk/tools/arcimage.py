"""Compile UI images into exact-size ArcSprite data; no runtime image decoder."""
import os
from pathlib import Path
import re

BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
FIT = ("contain", "cover", "stretch")
FIELDS = {"type", "name", "file", "size", "fit", "bpp", "mono_file", "mono_size",
          "mono_fit", "mono_threshold", "mono_dither", "mono_colors"}


def size(value):
    if (not isinstance(value, list) or len(value) != 2
            or any(type(n) is not int or not 1 <= n <= 256 for n in value)):
        raise ValueError("image size must be [width, height], each 1–256")
    return value


def fit_image(src, dst, fit="contain"):
    """Nearest pixel-centre sampling of a centered crop or transparent letterbox."""
    if fit not in FIT:
        raise ValueError("image fit must be contain, cover or stretch")
    w, h, rows = src
    dw, dh = dst
    if w <= 0 or h <= 0:
        raise ValueError("empty image")
    rw, rh = dw, dh
    if fit == "contain":
        if w*dh > h*dw:
            rh = max(1,(h*dw+w//2)//w)
        else:
            rw = max(1,(w*dh+h//2)//h)
    elif fit == "cover":
        if w*dh > h*dw:
            rw = (w*dh+h-1)//h
        else:
            rh = (h*dw+w-1)//w
    x0, y0 = (dw-rw)//2, (dh-rh)//2
    for y in range(dh):
        i = y-y0
        sy = (2*i+1)*h//(2*rh)
        yield [rows[sy][(2*(x-x0)+1)*w//(2*rw)]
               if 0 <= i < rh and 0 <= x-x0 < rw else (0,0,0,0) for x in range(dw)]


def shrink(src, dst, fit="contain"):
    """fit_image for a picture made smaller: every pixel is the mean of what it covers, so that thin lines stay."""
    w, h, _ = src
    dw, dh = dst
    n = min(8, max(1, min(w//dw, h//dh)))
    if n < 2:
        yield from fit_image(src, dst, fit)
        return
    fine = []  # n by n samples of a pixel
    for row in fit_image(src, [dw*n, dh*n], fit):
        fine.append(row)
        if len(fine) < n:
            continue
        line = []
        for x in range(0, dw*n, n):
            seen = [p for r in fine for p in r[x:x+n] if p[3] >= 128]
            line.append((*(sum(p[i] for p in seen)//len(seen) for i in range(3)), 255) if 2*len(seen) >= n*n
                        else (0,0,0,0))
        yield line
        fine = []


def luma(r, g, b):
    return (299*r+587*g+114*b+500)//1000


def split(count):
    """Where dark and light part in {brightness: pixels}: the two groups differ the most (Otsu)."""
    levels = sorted(count)
    if len(levels) < 2:
        return levels[0] if levels else 128
    total, whole = sum(count.values()), sum(k*n for k,n in count.items())
    best = below = weight = 0
    at = levels[-1]
    for low, high in zip(levels, levels[1:]):
        weight += count[low]
        below += low*count[low]
        apart = (below/weight-(whole-below)/(total-weight))**2*weight*(total-weight)
        if apart > best:
            best, at = apart, (low+high+1)//2
    return at


def shades(rows):
    count = {}
    for row in rows:
        for r,g,b,a in row:
            if a >= 128:
                k = luma(r,g,b)
                count[k] = count.get(k,0)+1
    return count


def solid(frames):
    """Frames in black and white for a black screen, without dots between.

    One split for all frames, so an animation does not flicker. What would vanish on black is kept: a dark part of a
    figure gets a lit edge, a dark tile shows its texture.
    """
    counts = [shades(f) for f in frames]
    every = {}
    for count in counts:
        for k,n in count.items():
            every[k] = every.get(k,0)+n
    common = split(every)
    for rows, count in zip(frames, counts):
        whole = sum(count.values())
        cut = len(frames) > 1 and all(p[3] >= 128 for row in rows for p in row)  # a tile without holes
        lit = [[a >= 128 and luma(r,g,b) >= common for r,g,b,a in row] for row in rows]
        if whole and 8*sum(map(sum,lit)) < whole:
            own = split(count)
            lit = [[a >= 128 and luma(r,g,b) >= own for r,g,b,a in row] for row in rows]
            if cut and len(count) == 1:
                lit = [[BAYER[y&3][x&3] < 2 for x in range(len(row))] for y,row in enumerate(rows)]
            elif cut and 2*sum(map(sum,lit)) > whole:
                lit = [[not v for v in row] for row in lit]
        h, w = len(rows), len(rows[0])

        def near(x, y):
            return ((x-1,y),(x+1,y),(x,y-1),(x,y+1))

        def hole(x, y):
            return not (0 <= x < w and 0 <= y < h) or rows[y][x][3] < 128
        edge = [] if cut else [(x,y) for y in range(h) for x in range(w) if not lit[y][x] and not hole(x,y)
                               and any(hole(*p) for p in near(x,y))
                               and not any(not hole(*p) and lit[p[1]][p[0]] for p in near(x,y))]
        for x,y in edge:
            lit[y][x] = True
        yield [[(255*v,)*3+(p[3],) for v,p in zip(*line)] for line in zip(lit,rows)]


def ends(palette, limit=15):
    """The darkest and the brightest colours of a palette."""
    order = sorted(range(min(limit,len(palette))), key=lambda i: luma(*palette[i]))
    if len(order) < 2:
        raise ValueError("a picture for Mono needs a dark and a light colour in the palette")
    return [order[0], order[-1]]


def pack(rows, bpp, palette, *, mono=None, threshold=128, dither=False):
    """Return indexed data and reserved transparent index. Opaque pixels never pick it."""
    if type(bpp) is not int or bpp not in (4,8):
        raise ValueError("image bpp must be 4 or 8")
    transparent = (1<<bpp)-1
    if mono is not None:
        if (not isinstance(mono,list) or len(mono)!=2 or mono[0]==mono[1]
                or any(type(n) is not int or not 0 <= n < min(transparent,len(palette)) for n in mono)):
            raise ValueError("mono_colors needs two distinct active palette indices below 15")
        if type(threshold) is not int or not 1 <= threshold <= 255:
            raise ValueError("mono_threshold must be 1–255")
        if type(dither) is not bool:
            raise ValueError("mono_dither must be true or false")
    elif not palette:
        raise ValueError("empty game palette")
    cache, data = {}, bytearray()
    choices = palette[:transparent]
    for y,row in enumerate(rows):
        indices=[]
        for x,(r,g,b,a) in enumerate(row):
            if a < 128:
                i=transparent
            elif mono is not None:
                light=luma(r,g,b)
                bias=(BAYER[y&3][x&3]*2-15)*8 if dither else 0
                i=mono[int(light >= max(1,min(255,threshold+bias)))]
            else:
                rgb=(r,g,b)
                if rgb not in cache:
                    cache[rgb]=min(range(len(choices)),key=lambda j:
                        3*(choices[j][0]-r)**2+4*(choices[j][1]-g)**2+2*(choices[j][2]-b)**2)
                i=cache[rgb]
            indices.append(i)
        if bpp == 8:
            data.extend(indices)
        else:
            if len(indices)&1: indices.append(transparent)
            data.extend((indices[i]<<4)|indices[i+1] for i in range(0,len(indices),2))
    return data, transparent


def source(ctx, value):
    if not isinstance(value,str) or not value or os.path.isabs(value):
        raise ValueError("image file must be a relative PNG inside the game")
    root=Path(ctx.dir).resolve()
    path=(root/value).resolve()
    if root not in path.parents or path.suffix.lower()!=".png" or not path.is_file():
        raise ValueError("image file must be a relative PNG inside the game")
    return path


def convert(ctx, asset, read_png):
    if set(asset)-FIELDS:
        raise ValueError("unknown image field(s): "+", ".join(sorted(set(asset)-FIELDS)))
    n=asset.get("name")
    if not isinstance(n,str) or not re.fullmatch("[A-Za-z_][A-Za-z_0-9]*",n):
        raise ValueError("image name must be a C identifier")
    color=read_png(source(ctx,asset.get("file")),max_pixels=1024*1024)
    use_override="mono_file" in asset
    monochrome=(read_png(source(ctx,asset["mono_file"]),max_pixels=1024*1024)
                if use_override else color)
    dims=size(asset.get("size"))
    mono_dims=size(asset.get("mono_size",dims))
    fit=asset.get("fit","contain")
    dither=asset.get("mono_dither",False)
    if type(dither) is not bool or use_override and dither:
        raise ValueError("mono_dither is a boolean for derived monochrome only")
    bpp=asset.get("bpp",4)
    small=list((fit_image if use_override else shrink)(monochrome,mono_dims,asset.get("mono_fit",fit)))
    if not (use_override or dither or "mono_threshold" in asset):
        small,=solid([small])
    for suffix, dims, rows, depth, opts in (
            ("color",dims,fit_image(color,dims,fit),bpp,{}),
            ("mono",mono_dims,small,4,dict(
                mono=asset.get("mono_colors") or ends(ctx.palette), threshold=asset.get("mono_threshold",128),dither=dither))):
        bytes_,transparent=pack(rows,depth,ctx.palette,**opts)
        w,h=dims
        symbol=f"{n}_{suffix}"
        ctx.out.append(f"static const uint8_t {symbol}_data[] = {{{','.join(map(str,bytes_))}}};")
        ctx.out.append(f"static const ArcSprite {symbol} = {{{w},{h},{depth},{transparent},1,{symbol}_data}};")
    ctx.out.append(f"static const arc::game_ui::Image {n} = {{&{n}_color,&{n}_mono}};")


def sprite(ctx, asset, sheet, read_png):
    """The one-colour copy of a sprite sheet, for Mono: solid black and white instead of a pattern of dots."""
    w,h,_=sheet
    fw,fh=asset.get("frame",[w,h])
    own="mono_file" in asset
    if own:
        sheet=read_png(source(ctx,asset["mono_file"]),max_pixels=1024*1024)
        if (sheet[0],sheet[1]) != (w,h):
            raise ValueError(f"mono_file must be {w}x{h} like the color one")
    dither=asset.get("mono_dither",False)
    if own and dither:
        raise ValueError("mono_dither is for derived monochrome only")
    frames=[[row[x:x+fw] for row in sheet[2][y:y+fh]] for y in range(0,h,fh) for x in range(0,w,fw)]
    if not (own or dither or "mono_threshold" in asset):
        frames=list(solid(frames))
    data=bytearray()
    colors=ctx.palette if len(ctx.palette) > 1 else [*ctx.palette,(0,0,0)]
    for frame in frames:
        data+=pack(frame,4,colors,mono=ends(colors),threshold=asset.get("mono_threshold",128),dither=dither)[0]
    n=asset["name"]
    ctx.out.append(f"static const uint8_t {n}_mono_data[] = {{{','.join(map(str,data))}}};")
    ctx.out.append(f"static const ArcSprite {n}_mono = {{{fw},{fh},4,15,{len(frames)},{n}_mono_data}};")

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
    dw, dh = size(dst)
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
                luma=(299*r+587*g+114*b+500)//1000
                bias=(BAYER[y&3][x&3]*2-15)*8 if dither else 0
                i=mono[int(luma >= max(1,min(255,threshold+bias)))]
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
    for suffix, dims, pixel_data, mode, depth, opts in (
            ("color",dims,color,fit,bpp,{}),
            ("mono",mono_dims,monochrome,asset.get("mono_fit",fit),4,dict(
                mono=asset.get("mono_colors",[0,7]), threshold=asset.get("mono_threshold",128),dither=dither))):
        bytes_,transparent=pack(fit_image(pixel_data,dims,mode),depth,ctx.palette,**opts)
        w,h=dims
        symbol=f"{n}_{suffix}"
        ctx.out.append(f"static const uint8_t {symbol}_data[] = {{{','.join(map(str,bytes_))}}};")
        ctx.out.append(f"static const ArcSprite {symbol} = {{{w},{h},{depth},{transparent},1,{symbol}_data}};")
    ctx.out.append(f"static const arc::game_ui::Image {n} = {{&{n}_color,&{n}_mono}};")

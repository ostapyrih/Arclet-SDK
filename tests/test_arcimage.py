import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"sdk/tools"))
import arcasset
from arcimage import ends, fit_image, pack, shrink, solid

CLEAR=(0,0,0,0)
BLACK=(0,0,0,255)
WHITE=(255,255,255,255)
GRAY=(128,128,128,255)


def png(path, rows, mode=6, transparent=None):
    def chunk(kind, data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
    raw=b"".join(b"\0"+b"".join(bytes(p) for p in row) for row in rows)
    head=chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]),len(rows),8,mode,0,0,0))
    trns=chunk(b"tRNS",transparent) if transparent is not None else b""
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+head+trns+chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b""))


class ImageTest(unittest.TestCase):
    def test_fit_and_crop(self):
        src=(4,2,[[BLACK,GRAY,WHITE,BLACK],[WHITE,BLACK,GRAY,WHITE]])
        contained=list(fit_image(src,[4,4]))
        self.assertEqual(contained,[[CLEAR]*4,*src[2],[CLEAR]*4])
        self.assertEqual(list(fit_image(src,[2,2],"cover")),[[GRAY,WHITE],[BLACK,GRAY]])
        stretched=list(fit_image(src,[8,4],"stretch"))
        self.assertEqual(stretched[0],[BLACK,BLACK,GRAY,GRAY,WHITE,WHITE,BLACK,BLACK])
        self.assertEqual(stretched[0],stretched[1])
        self.assertEqual(list(fit_image((1,3,[[WHITE],[BLACK],[GRAY]]),[5,2],"cover"))[0],[BLACK]*5)

    def test_palette_transparency_and_dither(self):
        palette=[BLACK[:3]]*15+[WHITE[:3]]
        # Brightest exact match is forbidden when it is the reserved transparent index.
        data, key=pack([[WHITE,CLEAR,(0,0,0,127)]],4,palette)
        self.assertEqual((list(data),key),([0x0f,0xff],15))
        p8=[BLACK[:3]]*255+[WHITE[:3]]
        self.assertEqual(pack([[WHITE,CLEAR]],8,p8),(bytes([0,255]),255))
        non, _=pack([[GRAY]*4]*4,4,palette,mono=[0,7])
        dim, _=pack([[GRAY]*4]*4,4,palette,mono=[0,7],dither=True)
        self.assertEqual(non,bytes([0x77]*8))
        self.assertEqual(sum((x&15)==7 for x in dim)+sum((x>>4)==7 for x in dim),8)
        edges,_=pack([[BLACK,WHITE,CLEAR]],4,palette,mono=[0,7],dither=True)
        self.assertEqual(edges,bytes([0x07,0xff]))

    def test_compiler_uses_authored_mono_and_key(self):
        with tempfile.TemporaryDirectory() as tmp:
            d=Path(tmp)
            png(d/"color.png",[[WHITE,CLEAR],[BLACK,WHITE]])
            png(d/"mono.png",[[BLACK,WHITE]])
            png(d/"key.png",[[(255,0,255),(0,0,0)]],mode=2,transparent=struct.pack(">HHH",255,0,255))
            self.assertEqual(arcasset.read_png(d/"key.png",max_pixels=64)[2],
                             [[(255,0,255,0),BLACK]])
            e={"type":"image","name":"portrait","file":"color.png","size":[2,2],
               "mono_file":"mono.png","mono_size":[2,1]}
            p=d/"assets.json"; p.write_text(json.dumps([e]))
            out=d/"generated/assets.h"
            arcasset.build(d,out)
            h=out.read_text()
            self.assertIn("portrait_mono_data[] = {7};",h)
            self.assertIn("arc::game_ui::Image portrait",h)
            self.assertIn("#include <arclet/game_ui.h>",h)

    def test_solid_picture_for_a_black_screen(self):
        dark, mid, light = (40,40,40,255), (90,90,90,255), (200,200,200,255)
        def lit(rows): return ["".join("." if p[3] < 128 else "#" if p[0] else "o" for p in r) for r in rows]
        # A dark body keeps its edge; next to a light part it needs none.
        body = [[CLEAR,light,light,light,CLEAR]]+[[CLEAR,dark,dark,dark,CLEAR]]*4
        self.assertEqual(lit(next(solid([body]))), [".###.",".ooo.",".#o#.",".#o#.",".###."])
        # Tiles: one split for the sheet, and the texture of a dark one stays.
        grass, soil, plain = [[light]*4, [dark]*4]*2, [[mid,mid,mid,dark]]*4, [[dark]*4]*4
        made = [lit(f) for f in solid([grass, soil, plain])]
        self.assertEqual(made[0], ["####","oooo"]*2)
        self.assertEqual(made[1], ["ooo#"]*4)
        self.assertEqual("".join(made[2]).count("#"), 2)
        self.assertEqual(lit(next(solid([[[dark,CLEAR]]]))), ["#."])
        self.assertEqual(ends([(9,9,9),(0,0,0),(250,250,250),(99,0,0)]), [1,2])

    def test_a_smaller_mono_picture_keeps_thin_lines(self):
        rows=[[WHITE if x%4==0 else BLACK for x in range(16)] for _ in range(16)]
        self.assertEqual(list(shrink((16,16,rows),[4,4]))[0], [(63,63,63,255)]*4)
        self.assertEqual(list(shrink((4,4,[[CLEAR]*4]*4),[2,2])), [[CLEAR]*2]*2)

    def test_a_sprite_has_a_mono_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            d=Path(tmp); p=d/"assets.json"; out=d/"out/assets.h"
            png(d/"a.png",[[WHITE,GRAY]]); png(d/"b.png",[[BLACK,WHITE]]); png(d/"c.png",[[WHITE]])
            def made(**more):
                p.write_text(json.dumps([{"type":"sprite","name":"a","file":"a.png",**more}]))
                arcasset.build(d,out)
                return out.read_text()
            self.assertIn("ArcSprite a_mono = {2,1,4,15,1,a_mono_data}",made())
            self.assertIn("a_mono_data[] = {112};",made())
            self.assertIn("a_mono_data[] = {119};",made(mono_threshold=100))
            self.assertIn("a_mono_data[] = {7};",made(mono_file="b.png"))
            for wrong in ({"mono_file":"c.png"},{"mono_threshold":0},{"mono_file":"b.png","mono_dither":True}):
                with self.assertRaises(SystemExit):
                    made(**wrong)

    def test_bad_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            d=Path(tmp)
            png(d/"a.png",[[BLACK]])
            p=d/"assets.json"
            for wrong in ({"size":[0,1]}, {"size":[257,1]}, {"fit":"crop-ish"}, {"bpp":2},
                          {"file":"../outside.png"},{"file":"/etc/x.png"},{"mono_colors":[0,15]},
                          {"mono_threshold":256}, {"mono_dither":"yes"},
                          {"mono_file":"a.png","mono_dither":True}, {"oops":3}):
                e={"type":"image","name":"a","file":"a.png","size":[1,1],**wrong}
                p.write_text(json.dumps([e]))
                with self.assertRaises(SystemExit):
                    arcasset.build(d,d/"bad.h")
            broken=d/"broken.png"
            broken.write_bytes((d/"a.png").read_bytes()[:-4])
            with self.assertRaises(SystemExit):
                arcasset.read_png(broken,max_pixels=64)
            with self.assertRaises(SystemExit):
                arcasset.read_png(d/"a.png",max_pixels=0)

"""Original hand-authored pixel masks; regenerates the PNG sources with stdlib only."""
from pathlib import Path
import struct
import zlib

HERE=Path(__file__).parent
HEX=("101624","23324a","182338","355371","566782","63a8a5","98a9bf","fff7df",
     "e77870","cb9661","ffcc79","8cbe9e","97bfdc","bb91b3","d99277","ff00ff")
PAL=[tuple(bytes.fromhex(x))+(255,) for x in HEX]

def write(name, rows):
    pixels=[[PAL[int(c,16)] if c!="." else (0,0,0,0) for c in row] for row in rows]
    w,h=len(pixels[0]),len(pixels)
    assert all(len(row)==w for row in pixels)
    def chunk(kind,data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
    image=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,6,0,0,0))
    image+=chunk(b"IDAT",zlib.compress(b"".join(bytes([0])+bytes(c for px in line for c in px) for line in pixels),9))
    (HERE/name).write_bytes(image+chunk(b"IEND",b""))

write("palette.png",["0123456789abcdef"])
write("pilot.png",[
    ".......111111........",
    ".....1134ccc411......",
    "....134ccc777c41.....",
    "...134c7777777c41....",
    "...14c777ee777c41....",
    "..134c77eeee77c431...",
    "..13c77eeeee977c31...",
    "..13c777e0e0e77c31...",
    "..13c777eeee977c31...",
    "..13c777e9ee977c31...",
    "...14c777ee777c41....",
    "...13ccb7777bcc31....",
    "....13cb5555bc31.....",
    ".....1334554311......",
    "...11113333311111....",
    "..135555bbbb555531...",
    ".135bbbb5ccb5bbbb531.",
    ".135bcbb5c7b5bbcb531.",
    "135bbbbb5335bbbbb531.",
    "135bbb55533555bbb531.",
])
write("pilot-mono.png",[
    ".......777777........",
    ".....7700000077......",
    "....770777777077.....",
    "...77077777777077....",
    "....7077700777707....",
    "...770770000770077...",
    "...707700000007707...",
    "...707700707007707...",
    "...707700000007707...",
    "...707700770007707...",
    "....7077700777707....",
    "....770777777077.....",
    ".....7700000077......",
    "......77777777.......",
    "...77700000077777....",
    "...770077777700077...",
    "..77007700007770077..",
    "..77077007700770077..",
    ".770077700007770077..",
    ".770770077770077077..",
])
write("badge.png", [
    "....aa....","...a77a...","..a7557a..",".a753357a.","a75311357a",
    "a75311357a",".a753357a.","..a7557a..","...a77a...","....aa...."])
station=[]
for y in range(32):
    row=[]
    for x in range(96):
        if y<4: c="0"
        elif (x*31+y*41)%193==0 and y<20: c="7"
        elif (x-69)**2+(y-15)**2<12**2: c="4" if x>69 else "3"
        elif (x-69)**2+(y-15)**2<13**2: c="6"
        elif y>23-((x//13)%3) and x<44: c=("3" if y%3==0 and x%6<4 else "1")
        elif y>26 and x>45: c="1" if (x//7)%2 else "2"
        else: c="0"
        row.append(c)
    station.append("".join(row))
write("station.png",station)

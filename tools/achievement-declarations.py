#!/usr/bin/env python3
"""Emit an opt-in declaration for a final .arc. Attestation, not a code analyzer."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

MAX_PACKAGE = 100 << 20
MAX_DECLARATIONS = 128
AWARD = re.compile(r"[a-z][a-z0-9_]{0,23}")
GAME = re.compile(r"[a-z0-9][a-z0-9_-]{0,26}")
VERSION = re.compile(r"[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}")


def build_declarations(project, package):
    if not 28 <= len(package) <= MAX_PACKAGE or package[:4] != b"ACL0":
        raise ValueError("invalid .arc package")
    offset, declared_size = struct.unpack_from("<II", package, 8)
    if offset != 28 or declared_size < 76 or offset+declared_size > len(package) or package[offset:offset+4] != b"ARCM":
        raise ValueError("invalid .arc manifest")
    game = package[offset+48:offset+76].rstrip(b"\0").decode("ascii")
    packed, = struct.unpack_from("<I", package, offset+8)
    src_version = project.get("version")
    if not isinstance(src_version, str) or not VERSION.fullmatch(src_version):
        raise ValueError("set a three-component version in game.json")
    version = tuple(map(int, src_version.split(".")))
    if (not GAME.fullmatch(game) or game != project.get("id") or not 1<=packed<=16777215
            or version != (packed>>16, packed>>8&255, packed&255)):
        raise ValueError("game ID/version does not match the final .arc")
    entries = project.get("achievements", [])
    if not isinstance(entries, list) or len(entries)>MAX_DECLARATIONS:
        raise ValueError("expected at most 128 declared achievements")
    normalized, seen = [], set()
    for entry in entries:
        if not isinstance(entry, dict) or set(entry) - {"id","title","goal"}:
            raise ValueError("expected achievement id, title and optional goal")
        code, title, goal = entry.get("id"), entry.get("title"), entry.get("goal", 1)
        if (not isinstance(code,str) or not AWARD.fullmatch(code) or code in seen
                or not isinstance(title,str) or not title.strip() or not title.isprintable()
                or len(title.encode("utf-8"))>48 or type(goal) is not int or not 1<=goal<=2147483647):
            raise ValueError(f"invalid or duplicate achievement: {code}")
        seen.add(code)
        normalized.append(dict(id=code,title=title,goal=goal))
    return dict(schema=1,game=game,version=packed,sha512=hashlib.sha512(package).hexdigest(),
                achievements=sorted(normalized,key=lambda a:a["id"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project_manifest", type=Path, help="frozen game.json used to build the package")
    parser.add_argument("package", type=Path, help="the exact final .arc submitted for review")
    parser.add_argument("output", type=Path, help="output .json path (must not already exist)")
    args=parser.parse_args()
    try:
        if args.package.stat().st_size>MAX_PACKAGE:
            raise ValueError("package exceeds 100 MiB")
        document = build_declarations(json.loads(args.project_manifest.read_text(encoding="utf-8")), args.package.read_bytes())
        payload=json.dumps(document,ensure_ascii=False,separators=(",",":"))+"\n"
        with args.output.open("x", encoding="utf-8") as output:
            output.write(payload)
    except (OSError,ValueError) as error:
        parser.error(str(error))

if __name__=="__main__":
    main()

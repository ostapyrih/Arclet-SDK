#!/usr/bin/env python3
"""Build one game directory (games/<id>/) into build/games/<id>.arc.

Internal build worker. Use arclet build <project>.

games/<id>/game.json:
  {"id": "...", "name": {"uk": "...", "en": "..."}, "type": "native" | "arduboy",
   "source": {"vendored": "vendor/..."}   # optional: sources live in a project subdirectory
   "license": "..."}

native  - C/C++ sources with game_main(const SystemApi*), see engine/include/arclet/system_api.h
arduboy - an unmodified Arduboy sketch (.ino + .h/.cpp), built against the Arduboy2
          library from third_party/ with sdk/arduboy2 patches and overlays applied.
"""
from concurrent.futures import ThreadPoolExecutor
import glob
import json
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BUILD = os.environ.get("ARCLET_BUILD_DIR")

# Same compilers as the firmware (ESP-IDF 5+/6 toolchain). Every game is built once per
# architecture; arcpack puts all segments into one .arc (spec 3.5).
_PKGS = os.path.join(os.environ.get("PLATFORMIO_CORE_DIR", os.path.expanduser("~/.platformio")), "packages")
ARCH_TOOLCHAINS = {
    "esp32": os.path.join(_PKGS, "toolchain-xtensa-esp-elf/bin/xtensa-esp32-elf-"),
    "esp32s3": os.path.join(_PKGS, "toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-"),
}
if os.environ.get("ARCLET_TOOLCHAIN"):
    ARCH_TOOLCHAINS = {arch: os.path.join(os.environ["ARCLET_TOOLCHAIN"], f"xtensa-{arch}-elf-")
                       for arch in ARCH_TOOLCHAINS}


COMMON = [
    "-Os", "-g0", "-fno-common",
    "-fno-tree-loop-distribute-patterns",   # no hidden memset/memcpy calls inside mini libc
    "-mtext-section-literals",              # literals live next to code (in text)
    "-ffunction-sections", "-fdata-sections",
    "-Wall", "-Werror=dangling-pointer", "-Werror=return-local-addr", "-Wno-unused-variable", "-Wno-unused-function",
]
C = ["-std=gnu11", "-ffreestanding", "-fno-builtin", "-Werror=implicit-function-declaration"]
CXX = ["-std=gnu++17", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-fno-use-cxa-atexit"]


def run(cmd, **kw):
    r = subprocess.run(cmd, **kw)
    if r.returncode:
        sys.exit(f"build_game: failed: {' '.join(cmd[:3])} ...")


def compile_all(commands):
    """Several files at a time. The messages come out whole, in the order of the files.

    ARCLET_COMPILER_LAUNCHER, a JSON list, is a program put in front of the compiler, such as a cache."""
    launcher = json.loads(os.environ.get("ARCLET_COMPILER_LAUNCHER") or "[]")

    def one(cmd):
        return cmd, subprocess.run([*launcher, *cmd], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT)

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        done = list(pool.map(one, commands))
    for _, result in done:
        sys.stderr.buffer.write(result.stdout)
    sys.stderr.flush()
    for cmd, result in done:
        if result.returncode:
            sys.exit(f"build_game: failed: {' '.join(cmd[:3])} ...")


def prepare_arduboy2():
    """Upstream Arduboy2 + our patches + our hardware overlay -> build/arduboy2/src."""
    dst = os.path.join(BUILD, "arduboy2")
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(os.path.join(ROOT, "third_party", "arduboy2", "src"), os.path.join(dst, "src"))
    for patch in sorted(glob.glob(os.path.join(ROOT, "sdk", "arduboy2", "patches", "*.patch"))):
        run(["patch", "-s", "-p1", "-d", dst, "-i", patch])
    for f in glob.glob(os.path.join(ROOT, "sdk", "arduboy2", "overlay", "*")):
        shutil.copy(f, os.path.join(dst, "src"))
    return os.path.join(dst, "src")


PROTO_RE = re.compile(
    r"^(?!static\b|inline\b|template\b|if\b|else\b|for\b|while\b|switch\b|return\b)"
    r"([A-Za-z_][\w:<>,\s\*&]*?[\s\*&])([A-Za-z_]\w*)\s*\(([^;{}()]*)\)\s*(?:const\s*)?\{",
    re.M)


def ino_to_cpp(ino_files, out_dir):
    """What the Arduino IDE does: concatenate .ino files, add Arduino.h and prototypes."""
    body = "".join(open(f, encoding="utf-8", errors="replace").read() + "\n" for f in ino_files)
    protos = []
    for m in PROTO_RE.finditer(body):
        ret, name = m.group(1).strip(), m.group(2)
        if name in ("setup", "loop") or ret in ("else", "return", "new", "delete"):
            continue
        args = re.sub(r"\s*=\s*[^,]+", "", m.group(3))  # drop default arguments
        protos.append(f"{ret} {name}({args});")
    # Prototypes go after the last #include so user types are known.
    includes = list(re.finditer(r"^\s*#include.*$", body, re.M))
    at = includes[-1].end() if includes else 0
    src = "#include <Arduino.h>\n" + body[:at] + "\n" + "\n".join(protos) + "\n#line 1\n" + body[at:]
    out = os.path.join(out_dir, "sketch.ino.cpp")
    open(out, "w").write(src)
    return out


def load_meta(game_dir):
    path = os.path.join(game_dir, "game.json")
    return json.load(open(path, encoding="utf-8")) if os.path.exists(path) else {}


def resource_path(game_dir, meta):
    if "resources" not in meta:
        return None
    name = meta["resources"]
    if not isinstance(name, str) or not name:
        raise ValueError("resources must name a file inside the game directory")
    path = os.path.realpath(os.path.join(game_dir, name))
    if not path.startswith(os.path.realpath(game_dir) + os.sep) or not os.path.isfile(path):
        raise ValueError("resources must name a file inside the game directory")
    return path


def achievement_header(meta, obj_dir):
    awards = meta.get("achievements", [])
    if not isinstance(awards, list):
        raise ValueError("achievements must be an array")
    seen = set()
    with open(os.path.join(obj_dir, "achievements.h"), "w", encoding="utf-8") as header:
        print("#pragma once\n#include <arclet/arclet.h>\nnamespace achievements {", file=header)
        for item in awards:
            if not isinstance(item, dict):
                raise ValueError("invalid achievement")
            code, title, goal = item.get("id"), item.get("title"), item.get("goal", 1)
            if (not isinstance(code, str) or not re.fullmatch("[a-z][a-z0-9_]{0,23}", code)
                    or code in seen or not isinstance(title, str) or not title.strip()
                    or not title.isprintable() or len(title.encode()) > 48
                    or type(goal) is not int or not 1 <= goal <= 2147483647):
                raise ValueError(f"invalid or duplicate achievement: {code}")
            seen.add(code)
            literal = json.dumps(title, ensure_ascii=False)
            print(f'constexpr arc::Achievement a_{code}{{"{code}", {literal}, {goal}}};', file=header)
        print("}", file=header)


def uses_3d(meta):
    """Games that list the "3d" feature draw through the console's render3d driver."""
    features = meta.get("requires", {}).get("features", []) + meta.get("uses", {}).get("features", [])
    return "3d" in features


def add_3d(meta, sources):
    if "jet" in meta:
        raise ValueError('"jet" is gone: Jet is now the console\'s 3D driver; list the "3d" feature instead')
    if uses_3d(meta):
        if meta.get("type", "native") != "native":
            raise ValueError("3d is for native games")
        sources.append(os.path.join(ROOT, "sdk", "r3d", "r3d.cpp"))


NOT_GAME = {"server", "build", "dist", "studio", "test", "tests", "node_modules"}


def game_sources(src_dir, kind):
    """Every .c and .cpp of the game. A sketch follows Arduino: its folder and all of src/."""
    found = []
    for folder, folders, names in os.walk(src_dir):
        if folder == src_dir:
            folders[:] = [d for d in folders if d == "src"] if kind == "arduboy" else [d for d in folders if d not in NOT_GAME]
        folders[:] = [d for d in folders if not d.startswith(".")]
        found += [os.path.join(folder, n) for n in names if n.endswith((".c", ".cpp")) and not n.startswith(".")]
    return sorted(found)


# <stdio.h> of the compiler declares these, but a console has no files behind them.
NO_FILES = ("fopen", "freopen", "fread", "fwrite", "fseek", "ftell", "fclose", "open", "read", "lseek")


def link(command):
    """Link, and say what to use when a game calls the C file functions."""
    done = subprocess.run(command, stderr=subprocess.PIPE, text=True, errors="replace")
    sys.stderr.write(done.stderr)
    if not done.returncode:
        return
    calls = sorted(set(re.findall(r"undefined reference to [`'](\w+)'", done.stderr)) & set(NO_FILES))
    if calls:
        sys.exit(f"build_game: {', '.join(calls)}: games have no C files. Read package data with arc_resource_open() "
                 "(<arclet/resource_file.h>), keep progress with arc_save_write(), or use Cloud Files.")
    sys.exit(f"build_game: failed: {' '.join(command[:3])} ...")


def prepare_project(project):
    """Common native and host input plan, within a unique build directory."""
    game_dir = os.path.abspath(project)
    meta_path = os.path.join(game_dir, "game.json")
    meta = json.load(open(meta_path, encoding="utf-8")) if os.path.exists(meta_path) else {}
    game_id = meta.get("id", os.path.basename(game_dir.rstrip("/")))
    kind = meta.get("type", "native")
    if not isinstance(game_id, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,26}", game_id):
        raise ValueError("Invalid game ID")
    if meta.get("sdk") != json.load(open(os.path.join(ROOT, "sdk.json")))["version"]:
        raise ValueError("SDK pin mismatch")
    if not BUILD:
        raise ValueError("Use arclet build or arclet_sdk.Project.build()")
    src_dir = game_dir
    if "source" in meta:
        src_dir = os.path.realpath(os.path.join(game_dir, meta["source"]["vendored"]))
        if not src_dir.startswith(os.path.realpath(game_dir) + os.sep) or not os.path.isdir(src_dir):
            raise ValueError("Vendored sources must be inside the project directory")

    obj_dir = os.path.join(BUILD, "games", game_id)
    os.makedirs(obj_dir)

    incs = ["-I" + os.path.join(ROOT, "engine", "include"), "-I" + os.path.join(ROOT, "sdk", "include"), "-I" + src_dir]
    from services import header
    header(meta, obj_dir)
    achievement_header(meta, obj_dir)
    incs.append("-I" + obj_dir)
    if os.path.exists(os.path.join(game_dir, "assets.json")):  # -> #include "assets.h"
        import arcasset
        asset_dir = os.path.join(BUILD, "assets", game_id)
        arcasset.build(game_dir, os.path.join(asset_dir, "assets.h"))
        incs.append("-I" + asset_dir)
    sources = game_sources(src_dir, kind)
    if kind == "native":
        import scene_build
        found = {os.path.realpath(p) for p in sources}  # scripts lie in the project as well
        sources += [p for p in scene_build.prepare(game_dir, obj_dir) if os.path.realpath(p) not in found]
    add_3d(meta, sources)
    if kind == "arduboy":
        lib = prepare_arduboy2()
        incs += ["-I" + os.path.join(ROOT, "sdk", "arduino"), "-I" + lib,
                 "-I" + os.path.join(ROOT, "sdk", "arduboytones")]
        inos = sorted(glob.glob(os.path.join(src_dir, "*.ino")))
        if inos:
            sources.append(ino_to_cpp(inos, obj_dir))
        sources += sorted(glob.glob(os.path.join(lib, "*.cpp")))
        sources += sorted(glob.glob(os.path.join(ROOT, "sdk", "arduino", "src", "*.c*")))
        sources += sorted(glob.glob(os.path.join(ROOT, "sdk", "arduboytones", "*.cpp")))
    elif kind != "native":
        sys.exit(f"build_game: unknown game type {kind!r}")

    return game_dir, meta_path, meta, game_id, kind, src_dir, obj_dir, incs, sources


def main():
    arches = ARCH_TOOLCHAINS
    if "--target" in sys.argv[2:]:
        target = "".join(sys.argv[sys.argv.index("--target") + 1:][:1])
        if target not in arches:
            sys.exit(f"build_game: unknown target {target!r}; expected one of {', '.join(arches)}")
        arches = {target: arches[target]}
    for arch, prefix in arches.items():
        if not shutil.which(prefix + "gcc"):
            sys.exit(f"Missing {arch} compiler. Set ARCLET_TOOLCHAIN to the Espressif Xtensa bin directory.")
    game_dir, meta_path, meta, game_id, kind, src_dir, obj_dir, incs, sources = prepare_project(sys.argv[1])
    sources += sorted(glob.glob(os.path.join(ROOT, "sdk", "runtime", "*.c*")))
    # A resource file is a byte range; the game defines its block format and index.
    flash = meta.get("flash_xip", False) or "resources" in meta
    # System apps and drivers are built in Arclet OS with its own packer.
    compatibility = meta.get("kind", "game") == "game"
    if compatibility:
        from arcpack import read_abi
        from compatibility import resolve
        try:
            resolve(ROOT, meta, read_abi())
        except ValueError as error:
            sys.exit(f"build_game: {error}")
        incs.append("-DARCLET_TRACK_USAGE=1")
    assembly = None
    if flash:
        if kind != "native":
            sys.exit("build_game: flash_xip and resources are for native games")
        path = resource_path(game_dir, meta)
        binary = os.path.join(obj_dir, "resources.bin")
        if path:
            shutil.copyfile(path, binary)
        else:
            open(binary, "wb").close()
        assembly = os.path.join(obj_dir, "flash.S")
        with open(assembly, "w") as f:
            f.write('.section .arc.xip,"a"\n.long 0x32504958, __arc_writable_offset\n'
                    f'.long {os.path.getsize(binary)}, __arc_ram_offset\n'
                    f'.section .arc.resources,"a"\n.incbin {json.dumps(binary)}\n.balign 16\n')
        sources.append(assembly)
    libraries = []
    elfs = []
    commands, objects = [], {}
    for arch, tc in arches.items():
        arch_dir = os.path.join(obj_dir, arch)
        os.makedirs(arch_dir, exist_ok=True)
        objs = []
        for i, src in enumerate(sources):
            obj = os.path.join(arch_dir, f"{i:02d}_{os.path.basename(src)}.o")
            if src == assembly:
                run([tc + "gcc", "-c", src, "-o", obj])
            else:
                is_c = src.endswith(".c")
                commands.append([tc + ("gcc" if is_c else "g++"), *COMMON, *(C if is_c else CXX), *incs, "-c", src, "-o", obj])
            objs.append(obj)
        objects[arch] = objs
    compile_all(commands)
    for arch, tc in arches.items():
        elf = os.path.join(BUILD, "games", f"{game_id}.{arch}.elf")
        link([tc + "gcc", "-nostdlib", "-T", os.path.join(ROOT, "sdk", "ld", "arc_module.ld"),
             "-Wl,--emit-relocs", "-Wl,--no-relax", "-Wl,--gc-sections", "-Wl,--no-undefined",
             *objects[arch], *libraries, "-lgcc", "-o", elf])
        elfs += ["--elf", f"{arch}={elf}"]
    sys.path.insert(0, os.path.join(ROOT, "sdk", "tools"))
    import arckeys
    key = os.environ.get("ARCLET_SIGN_KEY") or arckeys.dev_key()  # release builds pass the project key
    pack = [sys.executable, os.path.join(ROOT, "sdk", "tools", "arcpack.py"),
            os.path.join(BUILD, "games", f"{game_id}.arc"), game_id, *elfs]
    if "--memory-report" in sys.argv[2:]:
        pack += ["--memory-report"]
    pack += ["--key", key]
    if compatibility:
        pack += ["--compatibility"]
    if os.environ.get("ARCLET_SIGN_CERT"):
        pack += ["--cert", os.environ["ARCLET_SIGN_CERT"]]
    if os.path.exists(meta_path):
        pack += ["--meta", meta_path]
    if flash:
        pack += ["--flash"]
        if not meta.get("flash_xip", True):
            pack += ["--stream-resources"]
    if meta.get("server"):
        source = os.path.realpath(os.path.join(game_dir, meta["server"]))
        if not source.startswith(os.path.realpath(game_dir) + os.sep + "server" + os.sep) or not source.endswith(".cpp"):
            raise ValueError("server must be a C++ source inside the game server/ directory")
        wasm = os.path.join(BUILD, "games", f"{game_id}.server.wasm")
        # clang and its linker, or both inside the one Zig program that Studio installs.
        zig = os.environ.get("ARCLET_ZIG")
        obj = os.path.join(obj_dir, "server.o")
        run([*([zig, "c++", "--target=wasm32-freestanding"] if zig else ["clang++", "--target=wasm32"]), "-c",
             "-std=c++20", "-ffreestanding", "-mbulk-memory", "-Oz", "-fno-exceptions", "-fno-rtti", "-I" + os.path.join(ROOT, "sdk/include"), source, "-o", obj])
        run([*([zig, "wasm-ld"] if zig else ["wasm-ld"]), "--no-entry", "--strip-all", "--max-memory=1048576",
             "--export-if-defined=arc_instance", "--export-if-defined=arc_transfer", obj, "-o", wasm])
        pack += ["--server", wasm]
    run(pack)


if __name__ == "__main__":
    main()

# Arclet SDK

Arclet games are written in C/C++ and built into an `.arc` module: code, data, a relocation table, metadata, optional read-only resources and a signature.The system checks the package's signed requirements against the console, loads the module and calls its entry point; the SDK binds the interface tables (ABI 1.0) and calls `game_main(const ArcSys *sys)`. Games reach the hardware through those tables and can check what each console or the simulator has.

## Quick start

```bash
arclet new games/my-game "My Game"    # new game from the template
arclet run games/my-game              # ESP32 emulator and live profiler
arclet run games/my-game --port /dev/ttyUSB0  # developer board via USB
arclet sim games/my-game --frames 90 --snap 90 --out shots   # no window: snapshot of frame 90
arclet build games/my-game            # signed module games/my-game/build/my-game.arc
```

For native games, `arclet build` also prints a [memory report](api.md#session-memory) for each chip.

Install the [CLI, SDK and Xtensa toolchain](../../../README.md) first. Simulation and USB need optional Studio Core.

## Documents

| Document | About |
|---|---|
| [First game](first-game.md) | step by step: template, drawing, input, sound, saves |
| [2D helpers](2d.md) | sprite animation, tile collision and camera follow |
| [3D](3d.md) | meshes, textures, shadows and effects through the console's 3D driver |
| [Game UI and images](game-ui.md) | menus, HUD, confirmations, inventory, palette-ready PNG |
| [API reference](api.md) | every interface and the `arc::` wrappers |
| [Assets](assets.md) | PNG → sprites, tilemaps, palette; fonts; music; translations |
| [Simulator](simulator.md) | window, headless mode for CI, input recording, snapshots, audio |
| [Porting from Arduboy](porting-arduboy.md) | running an Arduboy2 game unchanged or nearly so |

## A game folder

```
games/<id>/
  game.json      id, uk/en names, type (native | arduboy), version, author, display modes, licence
  *.cpp, *.c     the code, also in subfolders (not server/, tests/, build/, dist/, studio/)
  assets.json    (optional) assets for the converter
```

`game.json`:

```json
{"sdk": "0.2.10", "id": "my-game", "name": {"en": "My Game", "uk": "Моя гра"}, "type": "native",
 "version": "1.0.0", "author": "Me", "display": ["color", "mono"], "license": "MIT", "ram": 20000,
 "canvas": {"min": [128, 64]},
 "requires": {"buttons": ["dpad", "a"]}, "uses": {"buttons": ["b", "x"], "features": ["audio"]}}
```

- `display`: the panels the game runs on (`mono`, `color`). `canvas.min` is the smallest canvas it lays out (default 128×64 with `mono`, else 160×120) and `canvas.formats` the colour depths it draws in (`index4`, `index8`). The OS refuses to start a game whose panel or smallest canvas this console cannot show.
- `requires` / `uses`: what the game cannot be played without, and what it uses when present. Buttons: `up down left right a b x y l1 r1 l2 r2 start select l3 r3`, or the groups `dpad` and `core`; the SDK records `a`, `b` and the d-pad as the actions `confirm`, `back` and `move`, which every console maps to its own controls. Also `"axes": 2|4`, `"pointer": true`, `hardware` (`color-display mono-display psram sd speaker piezo wifi gamepad`) and `features`: `audio net sd rumble local match sessions cloud-database cloud-files 3d`. Each feature puts the interface it needs in the signed manifest (required under `requires`, optional under `uses`); `net`, `cloud-database` and `cloud-files` also become permissions. The OS refuses a package whose required interfaces, actions or hardware the console lacks and says what is missing; an optional interface the console lacks is `NULL` in `ArcSys`. Default: `core` buttons.
- `ram`: minimum session heap budget in bytes at launch, including engine canvases and game allocations. `ram_wanted` is an optional target and defaults to `ram`.
- `resources`: optional path to a file inside a native game's directory. Its bytes are included in the signed `.arc`.
- `flash_xip`: defaults to `true` when `resources` is set. `true` lets the loader try executing code from flash; `false` uses RAM code and reads the resource from the package. See [package resources](assets.md#package-resources) for both paths.

## Module signatures

The SDK signs `.arc` packages with Ed25519. The first build creates your developer key `~/.arclet/keys/dev.key` (never committed). Developer firmware must trust your public key to load that signed module. For isolated QEMU tests, use `arclet run --test-build`. Release firmware verifies signatures against its trusted production keys, either directly or through a publisher certificate signed by a trusted root such as `keys/project.pub`. A damaged or modified signed module does not load.

For local testing, you can certify a publisher key with your developer key. This certificate works on developer firmware that trusts your key:

    python3 sdk/tools/arckeys.py publisher studio-x                    # ~/.arclet/keys/publishers/studio-x.key
    python3 sdk/tools/arckeys.py cert ~/.arclet/keys/dev.key ~/.arclet/keys/publishers/studio-x.pub "Studio X" studio-x.cert
    ARCLET_SIGN_KEY=~/.arclet/keys/publishers/studio-x.key ARCLET_SIGN_CERT=studio-x.cert arclet build games/my-game

Every `.arc` holds code for each supported chip (ESP32, ESP32-S3; RISC-V later); `arclet build` compiles them all and the console loads its own.

[Build a game with scenes and C++ behaviours](scenes.md)

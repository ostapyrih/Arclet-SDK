# Package format 1 and the requirements manifest (ABI 1.0)

An Arclet package (`.arc`) built by SDK 0.2.0 or newer is format 1. Every console,
the Store, Arclet Network, Studio and the CLI decide whether a package runs on a
console from the same signed bytes and by the same rule (`arclet_compat` in this SDK,
`os/kernel/loader/fit.h` in Arclet OS). Format 0 was the pre-release format: it is
refused before start with a request to rebuild.

All integers are little-endian.

## Layout

| Offset | Bytes | What |
| ---: | ---: | --- |
| 0 | 28 | `ArcHeader`: `"ACL0"`, `format_version` = 1, header size 28, manifest offset and size, segment table offset, segment count, Sessions policy |
| 28 | 356 | `ArcManifest` (below), then for a system app `ArcSystemManifest` and for a driver `ArcDriverManifest` |
| … | 32 × n | `ArcSegment`: architecture (1 ESP32, 2 ESP32-S3, 3 RISC-V, 128 WASM), `abi_major`, `abi_minor`, offsets and sizes |
| … | | segment bodies, each aligned to 4 bytes |
| end | 72 or 200 | signature envelope: `ARSG` (key id, Ed25519), optionally preceded by an `ARCC` publisher certificate |

## ArcManifest (356 bytes)

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `"ARCM"` |
| 4 | 2 | format (1) |
| 6 | 2 | size (356) |
| 8 | 4 | game version `major << 16 \| minor << 8 \| patch` |
| 12 | 4 | kind: 0 game, 1 system app, 2 driver |
| 16 | 6 | SDK version, three u16 |
| 22 | 3 | minimum Arclet OS, three bytes |
| 25 | 3 | OS floor: the oldest OS that has every required interface at its version |
| 28 | 1 | panels: bit 0 mono, bit 1 colour |
| 29 | 1 | canvas formats: bit 0 index4 (16 colours), bit 1 index8 (256) |
| 30 | 4 | smallest canvas, width and height (u16) |
| 34 | 2 | actions required, used: bit 0 confirm, 1 back, 2 move |
| 36 | 2 | analog axes required, used: 0, 2 or 4 |
| 38 | 4 | buttons required, used (`ARC_BTN_*`, u16 each) |
| 42 | 1 | pointer: 0 none, 1 uses, 2 needs |
| 43 | 1 | number of interface entries |
| 44 | 8 | hardware required, used (`ARC_HW_*`, u32 each) |
| 52 | 4 | permissions: bit 0 net, 1 cloud-database, 2 cloud-files |
| 56 | 8 | RAM needed and wanted, bytes |
| 64 | 8 | preview canvas (Store screenshots) |
| 72 | 80 | up to 20 interface entries `{u16 id \| 0x8000 if required, u16 version major << 8 \| minor}`, the rest zero |
| 152 | 28 | Game ID |
| 180 | 32 | English title |
| 212 | 48 | Ukrainian title |
| 260 | 32 | author |
| 292 | 64 | network hosts, comma-separated |

Interface ids: 1 core, 2 display, 3 gfx, 4 text, 5 input, 6 audio, 7 saves, 8 memory,
9 resources, 10 net, 11 local, 12 online, 13 database, 14 files, 15 achievements,
16 r3d, 64 system (system apps only).

## Admission

A console runs a package when all of these hold, checked in this order:

1. format 1 and a well-formed manifest;
2. a segment with the console's ABI major (1) exists, one of them is for this chip, and
   its ABI minor is not newer than the console's;
3. the console's OS is not older than the minimum OS;
4. every required interface is offered at the listed version or a newer minor;
5. the panel is one the package lists and the smallest canvas fits it;
6. every required action, button, axis and the pointer are there;
7. every required hardware bit is present.

The first failing check is the reason a console, the Store, Studio and the CLI all give.
Optional entries never refuse a package: the game finds an optional interface `NULL`.

## Where the values come from

`game.json` (`display`, `canvas`, `requires`, `uses`, `interfaces`, `net`, `ram`) gives
the requirements; the SDK's `sdk/compatibility.json` gives for each interface the OS in
which its version first appeared, which sets the OS floor. `min_system` in `game.json`
may raise the minimum above the floor, never lower it.

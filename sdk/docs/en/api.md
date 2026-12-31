# API reference

Headers: `<arclet/system_api.h>` (ABI 1.0, C) and `<arclet/arclet.h>` (short `arc::` C++ wrappers and the global `arc_sys`). The OS starts a game at `__arc_entry(const ArcHost *host)`; the SDK's start-up code asks `host->query(id, version)` for each interface and fills an `ArcSys` with one table per interface: `core`, `display`, `gfx`, `text`, `input`, `audio`, `saves`, `memory`, `resources`, `net`, `local`, `online`, `database`, `files`, `achievements`, `r3d`. Each table starts with `ArcInterface {id, version, size}`. An interface the console does not have is `NULL` in `ArcSys`; one the package lists as required is never `NULL`, because the OS refuses to start a package whose requirements it cannot meet (see [compatibility](../compatibility-wire.md)). ABI 1.x only appends: a game built for 1.0 runs on every later 1.x OS. Functions below are called as `sys-><interface>-><function>()`; the `arc::` wrappers do that for you. `sys->core->caps()` reports what is there now: `hardware` (`ARC_HW_*`: colour or mono display, PSRAM, a mounted SD card, speaker or piezo, Wi-Fi, a gamepad) and `services` (`ARC_SERVICE_*`: Arclet Network, Cloud Database, Cloud Files).

## System (`core`)

| Function | Description |
|---|---|
| `system_version()` | OS version string |
| `language()` | `ARC_LANG_EN` / `ARC_LANG_UK` from the settings |
| `battery_percent()` | 0..100, −1 when unknown |
| `should_exit()` | non-zero after HOME: save and return from `game_main` |
| `exit_to_launcher()` | the game asks to leave |
| `poll_event()` | `ARC_EVENT_PAUSE / RESUME / EXIT / NONE` |
| `rumble(ms)` | gamepad vibration, if there is one |
| `log(msg)` | a line to the serial console / simulator stdout |

## Time and frames (`core`)

| Function | Description |
|---|---|
| `set_frame_rate(fps)` | frame rate, default 30 |
| `next_frame()` | waits for the next frame, updates input; returns ms since the previous one |
| `frame_count()` | frame number |
| `millis()`, `micros()`, `delay_ms(ms)` | time; stops while the system holds the game (the gamepad dropped) |
| `random32()` | hardware random numbers (deterministic in the simulator) |

## Input (`input`)

The snapshot is updated by `next_frame()` or `update()`. `info(&out)` describes the controls: buttons, axes and whether there is a pointer. Games ask for actions (`confirm`, `back`, `move`) in `game.json`; the console maps them to its buttons.

| Function | Description |
|---|---|
| `buttons_held()` | buttons held (`ARC_BTN_*`) |
| `buttons_pressed()` / `buttons_released()` | changed this frame |
| `button_frames(btn)` | frames held, 0 = up |
| `set_repeat(delay_ms, rate_ms)` / `buttons_repeat()` | auto-repeat for menus |
| `pointer(&out)` | the finger on a touch panel, in canvas pixels: `x`, `y`, `down`, and `pressed` / `released` for this frame. All zero without a touch panel |
| `stick(axis)` | 0 lx, 1 ly, 2 rx, 3 ry: −32767..32767, y negative = up (0 without a stick). The board's own sticks, else a connected Bluetooth gamepad's |

## Display (`display`)

`info(&out)` gives the panel: `ARC_PANEL_MONO` or `ARC_PANEL_COLOR`, its size in pixels, orientation, safe margins and the canvas formats it shows (`ARC_CANVAS_INDEX4` = 16 colours, `ARC_CANVAS_INDEX8` = 256). A game asks for a canvas with `ArcCanvasRequest {min_w, min_h, max_w, max_h, formats, policy}`: `choose(&request, &mode)` answers with the mode the OS would open (size, format, integer scale and position on the panel), `open(&mode)` opens it. With `ARC_CANVAS_FIT` (the default) the canvas is the largest that fits the panel at a whole-number scale, centred with borders; it is never stretched. `arc::openCanvas()` asks for 128×64 to 160×120 in 16 colours: 128×64 on a mono 128×64 panel, 160×120 at ×2 on a 320×240 colour one. Returns <0 when nothing fits.

## Graphics (`gfx`)

One canvas of indexed colours, opened through `display`. `info(&out)` tells how the board draws (`ARC_RENDER_SOFTWARE` or `_GPU`), how many images can be registered and which effects it shows.

| Function | Description |
|---|---|
| `gfx_width()`, `gfx_height()` | canvas size |
| `gfx_palette(first, n, rgb565)` | set palette colours |
| `gfx_mono_map(levels)` | brightness 0..16 per colour in mono; NULL = by luminance |
| `gfx_remap(from, to)` | draw `from` as `to` (from==to resets) |
| `gfx_camera(x, y)` | offset for sprites and tilemaps |
| `gfx_clip(x, y, w, h)` | clipping; w ≤ 0 = whole canvas |
| `gfx_clear`, `gfx_pixel`, `gfx_line`, `gfx_rect`, `gfx_fill_rect`, `gfx_circle`, `gfx_fill_circle` | primitives |
| `gfx_image(s)` | register a 4/8 bpp sprite once; returns its image number (the same sprite gives the same number), or `ARC_GFX_EINVAL` / `ARC_GFX_EFULL` |
| `gfx_draw(image, frame, x, y, flags)` | draw a frame of an image: transparent colour, `ARC_FLIP_X/Y`, palette remap |
| `gfx_tilemap(tiles, m, x, y)` | tilemap: `tiles` is the image whose frames are the tiles, its size must match `m->tile_w/tile_h`; only visible tiles are drawn |
| `gfx_surface(w, h, format, transparent, &pixels)` | your own image of `ARC_PIXELS_INDEX4/INDEX8/RGB565` pixels, from the game's memory; write `pixels`, then `gfx_touch(image)` and draw it with `gfx_draw` |
| `gfx_touch(image)`, `gfx_release(image)` | tell the engine a surface changed; free an image or surface number |
| `gfx_effect(ARC_FX_*, strength)` | a full-frame effect: `ARC_FX_SCANLINES` (darkness 1..255, colour displays) or `ARC_FX_PIXELATE` (block 2..16); 0 turns it off. `ARC_GFX_EUNSUPPORTED` if this board cannot show it |
| `gfx_tag(tag)`, `gfx_pick(x, y)` | images, filled rectangles and filled circles drawn after `gfx_tag(t)` carry `t`; `gfx_pick` returns the top tag at a canvas point in the last shown frame (a transparent pixel does not count), 0 for none |
| `gfx_end_frame()` | show the frame (double buffered: start the next one right away) |

Games describe what to draw; they cannot read the finished frame. Per-pixel work goes into a surface, effects are asked for by name, and `gfx_pick` answers "what is at this point". Images, surfaces and fonts are freed when the game exits. `caps()->render`, `->images` and `->effects` say how this board draws frames.

The older path for Arduboy-style games: `present_mono(frame)` with a 1024-byte buffer. On a colour screen the system shows it in a two-colour theme, scaled by a whole number (2× on 320×240).

## 3D

Listed as the `3d` feature; drawn by the console's 3D driver (see [3D](3d.md)). Without one,
`caps()->render3d` is 0 and every call returns `ARC_GFX_EUNSUPPORTED`. The console picks the driver for its hardware: one for an accelerator when the board has it, the software driver otherwise.

| Function | Description |
| --- | --- |
| `r3d_texture(&tex)`, `r3d_mesh(&mesh)` | register an RGB565 texture or a mesh once; returns a handle, or `ARC_GFX_E*`. The arrays must stay in place |
| `r3d_touch(h)`, `r3d_release(h)` | the arrays of `h` changed; free `h` |
| `r3d_begin(&view)` | start a 160 × 120 view: camera, light, clear colour, horizon, `ARC_VIEW3_*` flags |
| `r3d_draw(mesh, &draw)` | a mesh at a pose, with an optional material, morph target and tag |
| `r3d_face(v, &material)` | a camera-space triangle of three vertices |
| `r3d_shadow(&shadow)` | shadows of this frame's meshes: `ARC_SHADOW3_MAP` or `ARC_SHADOW3_PLANE` |
| `r3d_effect(ARC_FX3_*, strength)` | cel, chromatic, antialias, bloom or motion, in the order asked; `caps()->effects3d` lists them |
| `r3d_end(x, y)` | draw the view onto the canvas at `x, y` |
| `r3d_pick(x, y)` | the tag of the nearest tagged mesh at a view point after `r3d_end`, 0 for none |

## Text

| Function | Description |
|---|---|
| `text_font(font)` | pick a font by number: `ARC_FONT_SMALL` (capitals, proportional), `ARC_FONT_MAIN` (5×7), `ARC_FONT_LARGE` (10×16) |
| `gfx_font(f)` | register your own font from the converter; returns its number |
| `font_data(font)` | the font behind a number (sizes and glyphs), NULL if none |
| `text_draw(s, x, y, c, align)` | UTF-8, `\n`, `ARC_ALIGN_LEFT/CENTER/RIGHT` relative to x; returns the width |
| `text_width(s)` | width in pixels |
| `text_box(s, x, y, w, c, align)` | word wrap within w; returns the height |
| `tr(table, id)` | string in the system language, English if there is no translation |

Every font has Latin, Ukrainian and Russian Cyrillic (including ґ, є, і, ї) and ’ « » – — … ° №. An unknown character is drawn as `?`.

## Sound

4 channels at 22,050 Hz. Waves: `ARC_WAVE_SQUARE`, `TRIANGLE`, `NOISE`, `SAMPLE`.

| Function | Description |
|---|---|
| `snd_note(ch, wave, hz, vol, ms)` | a note; vol 0..15; ms 0 = until `snd_stop` |
| `snd_sample(ch, s, vol)` | an int8 sample |
| `snd_stop(ch)` | silence a channel |
| `pan(ch, pan)` | -100 left, 0 centre, 100 right, for what the game plays on the channel |
| `music_mix(volume, pan)` | volume 0..15 (15 = as written in the song) and pan of music |
| `music_play(song)`, `music_stop()`, `music_playing()` | tracker music; effects win over music on their channel |
| `tone`, `tone_sequence`, `tone_stop`, `tone_playing` | simple one-voice sound (ArduboyTones format), channel 0 |
| `stream_open(buffer, frames, rate)`, `stream_write(pcm, n)`, `stream_space()`, `stream_close()` | the game's own mixer: a queue of mono int16 samples, 4000–48000 Hz, played on top of the channels |

`arc::streamOpen` returns false on consoles without a PCM speaker. `buffer` is the game's memory and
sets the delay: 1024 samples at 22050 Hz are 46 ms. Every frame write up to `streamSpace()`
samples; `streamWrite` never waits.

Stereo: `caps()->hardware` has `ARC_HW_STEREO` where left and right are heard apart. A console with
one speaker plays both together and ignores `pan`, so a game needs no second version of its sound.
`arc::streamOpenStereo` takes left and right in turn: its buffer holds `frames * 2` values, and
`streamWrite` and `streamSpace` count frames. A WAV with two channels becomes a mono sample;
`"stereo": true` in `assets.json` keeps both sides, at twice the size.

A piezo plays channel 0 only. The output (none / piezo / DAC / I²S) comes from the hardware profile; the game never sees it.

## Saves

Use named saves from the game task. Arclet OS 0.1.28 uses ABI 0.1; rebuild
native packages for it. ARCS v2 saves remain readable. Older ARCS v1
archives open as empty and are replaced on the first successful save.
Saves belong to the active player and game ID. Names are 1–32 bytes; the SDK
does not cap the number of records or impose a per-game storage quota.

| Function | Description |
|---|---|
| `arc_save_write(sys, name, buf, n)` | Write and commit a small save in one call. |
| `named_save_read(name, offset, buf, n)` | Read a chunk; returns bytes, `0` at EOF or `ARC_SAVE_ENOTFOUND` for a missing name. |
| `named_save_list(index, &entry)` | Start at `0`; returns `1` with the name and size or `0` at the end. Finish listing before changing saves. |
| `named_save_delete(name)` | Returns `1` if deleted or `0` if absent. |
| `named_save_begin(name, total)` → `named_save_append(buf, n)` → `named_save_finish(1)` | Write exactly `total` bytes in chunks. Only one write can be open at a time. |

Begin, finish and `arc_save_write` return `0` on success; append returns bytes
written. A negative result is an `ARC_SAVE_E*` error. Call `named_save_finish(0)`
to cancel. A failed append cancels the write. The previous save stays readable
until a successful commit and survives a failed write. The selected volume
must have room for the replacement archive while the old one still exists.
Exiting the game discards an unfinished write. Private one-shot test launches
cannot modify the player's persistent saves.

Arduboy EEPROM and Java ME RMS store their images as named saves. Arclet
Cloud transfers archives in chunks, including large named saves. A new
revision is visible only after the entire archive passes checksum verification.

## Online

For games that list `net` in `game.json` (`"uses": {"features": ["net"]}`, or `requires` if the
game is useless offline) together with the hosts they talk to:

```json
"uses": {"features": ["net"]},
"net": {"hosts": ["api.example.org"]}
```

On the first start the console asks the player whether the game may go online. Example:
[`sdk/examples/online-clock`](../../examples/online-clock).

| Function | Description |
|---|---|
| `net_status()` | `ARC_NET_ONLINE`, `ARC_NET_CONNECTING`, `ARC_NET_OFF`, or `ARC_NET_DENIED` (no `net` in game.json, or the player said no) |
| `arc_network_status(sys)` / `arc::networkStatus()` | With Wi-Fi, returns ARC_NET_ONLINE for a ready service or ARC_NETWORK_UNAVAILABLE. Studio supports ARCLET_SIM_NETWORK=online, unavailable, connecting, denied, off. |
| `time_unix()` | UTC seconds from the network; 0 until the console has synced its clock. Works for every game |
| `http_get(url, buf, n, &status)` | HTTPS GET into `buf`; returns the body's length or `ARC_NET_E*`. Only `https://` to a listed host. Blocks up to ~20 s: draw a "loading" frame first |
| `content_save(name, data, n)` / `content_load(name, offset, buf, n)` / `content_size` / `content_erase` | the game's own downloaded files (levels, pictures), 256 KB in all, deleted with the game. Names: 1..24 of `a-z 0-9 _ . -` |

Errors: `ARC_NET_EDENIED`, `ARC_NET_EOFFLINE`, `ARC_NET_EHOST` (not https or not listed),
`ARC_NET_ETOOBIG` (the answer does not fit), `ARC_NET_EFAIL` (see `status`). In the simulator the
network is off and content is kept next to the saves.

## Publishing in the Store

Create a [Developer Console](https://developer.arcletos.com/) project matching the ID in `game.json`.
Run `arclet login` and `arclet upload games/my-game`. Arclet builds the sources for every console.

Use Test build to send a package to your own console; it must fit in the free storage. Compare the first 12 SHA-512 characters and confirm within 30 minutes. This is a one-time offline run with temporary saves. Native code can access device memory, so only run trusted builds. For online tests create a project on a separate Development installation. Pass its URL with `--network` for login, upload and online, and register the version in the Development console.

Complete the listing, add 2–6 distinct screenshots and submit for review. Each release needs a higher version. Analytics reports player activity and downloads. Services shows monthly consumption and current game state.

## `arc::` wrappers (C++)

`frameRate, nextFrame, running, held, pressed, released, repeat, width, height, clear, pixel, line, rect, fillRect, circle, fillCircle, sprite, tilemap, camera, endFrame, font, text, tr, note, music, saveRead<T>, saveWrite<T>`. These call the interface tables in `arc_sys`.

## Module limits

- No C/C++ standard library from the system. `sdk/runtime` provides `memcpy/memset/strlen/...` and `snprintf` (no `%f`). Use the session heap for dynamic memory.
- RAM-loaded code uses executable memory (EXEC). Writable data and BSS use DRAM. With XIP, code and read-only data can be mapped from flash.
- System calls only through the interface tables. The packer refuses a module that refers to addresses outside itself.

## Session memory

The `memory` interface: `alloc`, `resize`, `free` and `stats`. Allocations are uninitialised
and belong to the game until freed or until the session ends. Pass `0` for
internal RAM or `1` to prefer PSRAM with internal RAM fallback. A failed resize
returns `NULL` and preserves the original block; a resize to zero frees it.
A resize may temporarily need enough space for both blocks.

`memory_stats` reports the two pools separately, including bytes charged to
engine canvases, launch limits, peaks, current headroom, and the largest
estimated contiguous allocation. Other system activity can change what fits.
`ram` in `game.json` is the minimum session budget in bytes at launch;
`ram_wanted` is an advisory target. Use actual stats to size optional caches.

For native games, `arclet build` prints static allocations per chip: EXEC
and DRAM for RAM loading, plus DRAM and mapped resources for XIP-enabled
builds. It shows the task stack, required and desired heap budgets, and
standard double-buffered canvas estimates separately. Canvas buffers count
towards the game heap when used. The report cannot predict actual runtime
allocations; use `memory_stats` or the [simulator](simulator.md) to test them.

## Package resources

See [Assets](assets.md#package-resources) for `game.json` settings. The `resources` interface; call these from the game task:

| Function | Description |
|---|---|
| `size()` | Size in bytes, or `0` for a game without resources. |
| `read(offset, buf, n)` | Read up to `n` bytes. Returns bytes read, `0` at the end, or `-1` on failure. |
| `map()` | Read-only view valid until game exit, or `NULL` if unavailable. |

`<arclet/resource_file.h>` reads the same bytes like a file, in C and C++:
`arc_resource_open(&f, offset, size)`, `arc_resource_read`, `arc_resource_seek` and
`arc_resource_tell`. `offset` and `size` open one entry of a packed file; `size` 0 means up
to the end. Games have no `fopen`: use this for package data and saves for progress.

Always keep a `read` path for consoles that cannot map the resource
and for the desktop simulator.

## Achievements

In game.json add an array such as "achievements": [{"id":"five","title":"Five taps","goal":5}].
Use unique IDs matching [a-z][a-z0-9_]{0,23} and printable titles up to 48 UTF-8 bytes.
Keep the ID and positive integer goal (default 1) stable across releases.

Include "achievements.h" in C++ and call achievements::a_five.progress(taps) when the absolute
count changes, or achievements::a_five.unlock() to finish. Report 0 to show an unstarted goal.
The OS keeps the highest value per player and game. A first unlock shows a notification and
returns 1. Other successful calls return 0. A negative value means unavailable or failed.
See sdk/examples/achievements.

## Local multiplayer

Declare `"requires": {"features": ["local"]}` in game.json. For optional multiplayer use
`uses.features` and check `arc_sys->local != NULL`. See `sdk/examples/tap-race`.

1. Create `ArcLocal room{};`. Call `arc::local(room, ARC_LOCAL_HOST, 1)` to host or
   `arc::local(room, ARC_LOCAL_SCAN, 1)` to discover rooms. The last argument is the game
   protocol version. Change it for incompatible formats. Game IDs and protocols must match.
2. Poll with `arc::local(room)` every frame. Pass a nonzero room ID from `room.rooms`
   to `ARC_LOCAL_JOIN`, then use `ARC_LOCAL_READY` with argument 1 in the lobby.
   The host (slot 0) calls `ARC_LOCAL_START` when everyone is ready. players and ready are bit masks.
3. During `ARC_LOCAL_PLAYING` each poll returns at most one packet. Nonzero size means
   sender holds the slot index and data holds the payload. Fill data and size (1–230 bytes)
   and call `arc::local(room, ARC_LOCAL_SEND)` to broadcast. Packets are public and unreliable.
   Validate input, repeat state updates and never send secrets. Negative results indicate errors.
4. Host timeout (3.5 s) yields `ARC_LOCAL_LOST`. End the session with `ARC_LOCAL_LEAVE`.
   ESP-NOW uses channel 6 while the regular Wi-Fi connection is suspended.

Run
`arclet sim sdk/examples/tap-race --window` twice on the same computer. Studio uses loopback UDP.
For scripted headless matches pass `--realtime` with `--input` to each process.

## Online matches

Add `"match"` to uses.features in game.json for optional multiplayer or to
requires.features for an online game. Use `<arclet/rooms.h>` from the game. Online Race calls
`arc::rooms::race()` after graphics initialization for quick play (A),
a private room (Up) or an invitation code (Down). Tap Race opens the same
screen with Up. For a custom UI use `arc::Rooms::request` and poll it.
Arclet ID chat shows codes. The OS synchronizes saves automatically.
Run `arclet online sdk/examples/online-race --nick PlayerOne --in-game`
to try the in-game controls. In Studio use two accounts and the same game version. Replace CODE
with the first player's room code.

    arclet online sdk/examples/tap-race --nick PlayerOne --host
    arclet online sdk/examples/tap-race --nick PlayerTwo --join CODE

Omit the room option for quick play. Use --resume for an existing room or
--players 2 through 4 for the start threshold. Studio prompts for the password
and stores a local device ID per nickname.

Call `arc::match(room)` with `ArcLocal room{}` every frame to receive packets
and maintain the connection. A return value of -1 means no session. States
are ARC_LOCAL_JOINING, ARC_LOCAL_PLAYING and ARC_LOCAL_LOST. Read slot (0–3),
players (bitmask) and, when size is positive, data and sender. Fill data and
size (1–230 bytes) and call `arc::match(room, ARC_MATCH_SEND)` to send.
Relay forwards to all other seats. UDP is unreliable and unencrypted.
Repeat snapshots or number inputs as in the examples.

### Server logic

See sdk/examples/online-race. Set `"server":"server/race.cpp"` in game.json.
Building via sdk/tools/build_game.py requires clang++ with wasm32 and wasm-ld
(lld), or `ARCLET_ZIG` with a path to Zig. Arclet Studio installs it for you.
Include `<arclet/server.h>` and implement
`int arc_event(int event, int seat, int size)`. ARC_JOIN, ARC_PACKET and
ARC_LEAVE identify a player. ARC_TICK runs at 10 Hz. ARC_FINISH ends the match.
Read input from packet. Write the response into the same buffer and return
the length to broadcast (sender 255) or zero for no output.

The build writes the module to `<id>.server.wasm`, next to the `.arc`. The `.arc` for
consoles never contains it: when you upload the `.arcb`, Arclet builds the module and keeps
it in Arclet Network.

Each room has a private instance with no imports, up to 1 MiB of code,
1 MiB linear memory, 5 ms per call and 35 ms execution per second.
Network checks the signed Store every five minutes. Bump the game version
on every module change. WASM matches need that exact version registered.

## Universal sessions and services

Start with `arclet new games/demo --sessions` or read `sdk/examples/session-lab`.
The signed catalog's `sessions` policy sets `max_players` (1–32), `player_create`,
`relay` and `wasm`. When player creation is off only the project owner can
create sessions. WASM requires a server segment.
Set `SessionOptions.maxPlayers` to 1–32 when creating an ordinary room.
Signed `max_players` still applies to automatic matchmaking and Runtime templates.

Use one `arc::Services` from `<arclet/services.h>`. Requests return true when
queued. Call `poll()` each frame until nonzero. Read result only on 200.
409 means conflict or unavailable; a negative status means local failure. Use up
to 24 ASCII letters, digits, underscores or hyphens in tags. Sessions do not
persist state; use [Cloud Database](https://docs.arcletos.com/cloud-database/).

- Use create(options), find(tag,mode,cursor), join(code), invite(code,nick),
  start(code), resume(code) and leave(code). Codes are 12 characters.
  Check result.canCreate, count, entries and next. Disconnected seats have a
  30-second grace period.
- rpc(method,nonce,bytes,size) calls the game's server code with up to 64 bytes. After a
  lost reply repeat the identical request with the same unique 8–12 character nonce: for
  an hour it returns the first answer. The answer is `value()`, `result.count` bytes. Open
  Database or Files once first, a missing object is enough. See Server code below.
- ARC_SESSION_INIT(unsigned capacity) and ARC_SESSION_ACCEPT(unsigned long long
  account,unsigned seat) return 1 to accept. arc_event handles JOIN, LEAVE, PACKET, TICK and FINISH. Return
  ARC_END_SESSION to close. Players::snapshot(state,seat) targets one player,
  omit seat for broadcast.
- See `https://github.com/ostapyrih/Arclet/blob/de28d31aa0ac79bb64db90d1bc6cc7ef8fac8d29/studio/tests/netcode.cpp` for NetObject, NetVar and NetTransform.
  Retain an acknowledged Baseline per observer. Send exactly the byte count
  returned by encode. Send a full snapshot on join or lost baseline.
  Validate owns on the server. Use World and Players for retried commands.

### Server code

`<arclet/cloud_server.h>` gives the game's `server/*.cpp` Cloud Database and Files. Rules
guard players only: the server reads and writes everything of its game in the current
environment. `co_await` never blocks, and the code is the same in a call, a match and Runtime:

```cpp
#include <arclet/cloud_server.h>

arc::Task award(arc::Call &call) {
  arc::Document<256> best;
  auto got = co_await arc::database.get("scores", "best", best);
  if (!got && !got.missing()) co_return;  // no reply: refused, nothing is saved
  best.set("score", best.integer("score") + 1);
  if (co_await arc::database.put("scores", "best", best)) call.reply(1);
}
ARC_SERVER_CALL(call) { return call.is("award") ? award(call) : arc::Task{}; }
```

- `database.get/put/erase/list/all` and `files.read/write/erase/list/all`. The result is true
  on success; check `missing()`, `conflict()` or `status`. `put(...).at(revision)` writes
  only over that revision, `.at(0)` only creates.
- `database.of(account)` picks a player's own objects in a private collection. In a call
  that is the caller by default; a match and Runtime must name the player.
- `Document<N>` is one JSON object: `integer`, `number`, `boolean`, `text`, `raw`, `set`,
  `setRaw`, `remove`. `Files` keeps raw bytes, such as a whole `struct`.
- All writes of one call are saved together. In a match each request is saved on its own.
- Runtime: start loading in ARC_SESSION_INIT, accept input once it is loaded, save from
  time to time, and once more on ARC_FINISH. The server waits up to 3 seconds for that save.
- A call may take 2 seconds and 50 ms of CPU. Global objects need constant initializers.
  Define ARC_CLOUD_MAILBOX (8192) before the include for larger documents and
  ARC_CLOUD_MEMORY (32768) for more or larger running tasks.

See `sdk/examples/server-demo`.

### Studio

`arclet online sdk/examples/session-lab --development --nick Alice --nick Bob --lag 30 --loss 5 --stats`
launches two clients against local Compose with the signed example catalog.
Production is the default. Use `--network https://...` for a separate installation.
Give each installation a separate database. Delay in milliseconds and loss
percentage apply to incoming UDP. `--cut 10` disconnects both directions after
10 seconds. Stats report seat, presence, state, bytes, drops and queue depth.
Use `--cloud` to sync account-specific saves before and after a successful run,
including offline titles. Linked consoles automatically sync ARCS including RMS.

### Developer Console service settings

Sign in with `arclet login` as the project owner. Run `arclet services games/my-game`
for a single sync or add `--watch` for ongoing sync. Build, run, sim and upload
do not sync the draft implicitly. For a separate service, set ARCLET_NETWORK for
sync and pass the same server to `login --network`. Store listing fields are `name` and
`description` (en/uk), `cover` (relative PNG/JPEG path), optional `icon`
(relative square PNG/JPEG path, rendered as a 16×16 pixel icon in Store tiles)
and `screenshots` (an ordered array of up to six relative PNG/JPEG paths, each
up to 1 MiB and 2048 × 2048). Downloads go into store-media/. Removing a draft
image keeps the file on disk. Existing SVG/WebP covers stay local. Keep titles
within 31 UTF-8 bytes for English and 47 for Ukrainian.

The Builds page reads `requires`, `uses`, `display`, RAM, network hosts and
package metadata. Matchmaking edits `sessions.max_players` (1–32),
`player_create`, `relay` and `save`. WASM follows the relative server source
path.
Achievements and server paths sync, but the code and local source settings
stay on disk. The following service flags also sync.

```json
"services": {"matches": true, "runtime": false, "awards": false}
```

Include the generated header `arclet_services.h` and guard optional code
with `#if ARCLET_SERVICE_RUNTIME` or the matching uppercase flag. Rebuild to use
new values. Existing sessions, match features, server and achievements can seed
unset flags. Flags do not implement gameplay, alter signed policies, remove
server code or disable profile cloud sync. Keep the sessions and server fields
and achievement definitions in source. Use explicit false to disable a flag.
Independent changes merge. For conflicts compare both copies before running
`arclet services games/my-game --prefer local` or `--prefer remote`.

## Cloud Database

Use `arc::Database` from `<arclet/database.h>` to store JSON objects of up to
4 KiB with revision checks. Declare the `cloud-database` capability and enable
the project’s Database collection. Paired private Testers builds and Store
releases use separate records. This is not a player save backup. See the
[Database demo](../../examples/database-demo/README.md) for get, put and delete.

## Automatic matchmaking and managed instances

SDK 0.1.8 adds `<arclet/matchmaking.h>` (`join`, `refresh`, `cancel`) and
`<arclet/runtime_instances.h>` (`join`, `prepare`, `transfer`). The
same Sessions policy and one asynchronous request channel apply. A
linked call to either API raises the signed package floor to Arclet OS
0.1.50 without raising it for old Sessions-only games. Studio Core
0.1.4 supports both paths without a console.

Managed instance keys are developer-chosen strings; the game owns any
persistent state. A transfer keeps the old connection until the target
accepts the new one. See the [Network guide](https://github.com/ostapyrih/Arclet-Network/blob/main/docs/runtime-instances.md).

## Cloud Files streams

Declare `cloud-files` and include `<arclet/files.h>`. Enable Files and
choose a collection policy in Network. The developer can set
`validate.file.maxBytes` up to the service ceiling of 8 MiB per file.
The collection quota is 64 MiB. Database documents keep their own 4 KiB limit.

For a file in memory use `files.put(collection,key,schema,revision,data,size)`.
For a stream, start with `files.beginPut(collection,key,schema,revision,totalBytes)`.
Supply exactly that many bytes in order with `files.write(chunk,count)`.
Reuse the buffer after each successful call. A zero return denotes acceptance.
Call `poll()` from game ticks after the last write. Expect 204 and save
`files.result.revision`. Use revision 0 for creation. A stale revision yields 409.

Start a download with `files.get(collection,key)`. After `poll()` returns 200,
read `files.result.length` bytes using repeated `files.read(buffer,capacity)`.
Each positive result is the number of bytes copied. Use a small reusable buffer
and call `files.cancel()` to abandon a transfer. A server write may already
have committed. Use `erase(collection,key,schema,revision)` to delete.

Files larger than 4096 bytes require a streaming firmware build. The console
stages them on mounted SD or internal storage with sufficient free space.
Small transfers also work on earlier firmware. Rebuild with the streaming SDK
to use the wider result length and incremental writes. See `examples/files-demo`.

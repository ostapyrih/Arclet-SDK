# soft3d: the software 3D driver

`soft3d` implements the render3d driver interface
([`engine/include/arclet/render3d.h`](../../../engine/include/arclet/render3d.h)) in software,
with the vendored [Jet](../../../third_party/jet/README.md) rasterizer (MIT). It is for ESP32
and ESP32-S3 colour consoles. The game side is described in [3D](../../docs/en/3d.md).

Arclet OS builds this source into a signed driver module (`"kind": "driver"`) and publishes it
in the system catalog; the OS loads it next to a game that lists the `3d` feature. The
simulators link it into the host build instead.

- Entry: `sdk/drivers/runtime/entry.cpp` runs the module's constructors and returns
  `arc_driver_main(host)`, the function table.
- Memory: every buffer (colour, depth, sort, shadow map, effects) comes from the game's heap
  through `SystemApi::memory_alloc`, so it counts against the game's RAM and is freed when the
  game ends. The colour buffer is a keyed RGB565 `gfx_surface`; `end` draws it onto the canvas.
- `pick` tests the tagged draws' triangles against the screen point and the depth buffer; the
  depth buffer never leaves the driver.

Another driver (a GPU board) implements the same table; games do not change.

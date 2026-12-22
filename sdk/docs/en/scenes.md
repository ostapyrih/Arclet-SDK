# Scene games

Start with [Scene Run](../../examples/scene-run). Build from a writable copy.
Press A to enter, A again to collect, B to return, A to reload and B to leave.
The score is 1 on the first return and 0 on the next. The level is rebuilt
on each entry.

## Opt in

Use a native game with a schema 1 Studio graph. Add a `runtime` object to
`studio.json` only when ready to use the generated entry point. Move existing
gameplay into scripts and keep just one entry point. A project without
`runtime` keeps its own `game_main`. The host and Xtensa builds both use
`prepare_project` to compile the graph into `scene_data.h` and `scene_data.cpp`
in the build directory. The frame loop uses tables and never reads JSON.

- `runtime.spare` is the number of extra actor slots per level. It defaults to 0.
- `runtime.metrics` enables serial logging of transition duration in microseconds
  and internal game allocation counters in bytes. Timing includes destruction,
  allocation and create hooks. The peak covers the whole session.
- `runtime.scripts` maps each project-relative `scripts/*.cpp` path to a unique
  C++ symbol in `type` and a `fields` map. All C++ sources under scripts are
  compiled. Include `"scene_data.h"` and define the declared
  `const arc::scene::Behaviour game_scripts::Name`. See [Player](../../examples/scene-run/scripts/play.cpp).
- A Script component references its registered `source`. Supply exactly the
  declared `values`. Read signed 32-bit integers via `actor.integer("speed")`,
  booleans via `actor.boolean("enabled")` and object IDs from the same
  document via `world.reference(actor, "target")`. Check for null after removal.
  Each actor supports one script and one sprite. Parent offsets and prefab
  instances are flattened at build time. Positions are signed 16-bit integers
  at load. A prefab object's runtime ID includes the instance path, e.g.
  `marker.hint`.
- An object with `"visible": false` and everything under it start hidden: no
  sprite and no draw hook. Their scripts and contacts still run. Set
  `actor.visible` to change it during the game. A new clone starts as authored.

## Frame order and ownership

The runtime releases the previous scene before allocating the next actor
pool. It binds the original slots before the create hooks. Each frame samples
input, activates queued actors, runs update, tests pairs with positive width
and height for overlap, dispatches contact, draws sprites and draw hooks,
then ends the frame and destroys removed actors. Contacts repeat while
overlapping. The first accepted `world.go("menu", score)` wins over button
routes. The next scene receives only the explicit integer in `world.carry`.
Button routes default to zero. Remaining actors receive destroy in reverse
slot order on exit.

`world.spawn("goal", x, y)` clones an authored definition into a spare slot
or returns null. It activates on the next activation pass. `world.remove(actor)`
immediately excludes the actor from further updates and drawing. Release
script-owned resources in destroy. Do not retain actor pointers across
removal or scene changes. Use `actor.state` for one local integer.

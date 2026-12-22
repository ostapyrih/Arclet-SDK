# Scene games

Start with [Scene Run](../../examples/scene-run). Build from a writable copy.
Press A to enter, A again to collect, B to return, A to reload and B to leave.
The score is 1 on the first return and 0 on the next. The level is rebuilt
on each entry.

## Scenes or code

A game is made of scenes or of its own code, never both. With `studio.json` it is
a game of scenes: the SDK generates `game_main`, and behaviour lives in scripts.
Without `studio.json` the game has its own `game_main`. A build with both stops
and names the file with the extra `game_main`. The host and Xtensa builds both use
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
  Fields can also hold assets and scenes: `sprite`, `sound`, `music` and `scene`
  with the functions of the same names. An empty one gives null, and `play`
  accepts it. Parent offsets and prefab instances are flattened at build time.
  Positions are signed 16-bit integers at load. A prefab instance is the first
  object of the prefab itself; the other objects have the instance path in
  their runtime ID, e.g. `marker.hint`.
- An object with `"visible": false` and everything under it start hidden: no
  sprite and no draw hook. Their scripts and contacts still run. Set
  `actor.visible` to change it during the game. A new clone starts as authored.

## Components

An object has one script and one look: `Sprite`, `Animation` or `Tiles`.

| Component | What it does |
| --- | --- |
| `Animation` | `clips`: `name`, `asset`, `frames`, `ms` per frame, `loop`, `when` (`still`, `moving`, `rising`, `falling`), `next` after a clip that does not loop, `sound`. The first clip whose condition holds is shown. `world.animate(actor, "name")` chooses one from code, `world.release(actor)` returns to the conditions. |
| `Tiles` | A layer of `rows` with comma-separated tile numbers, -1 for none. Numbers in `solid` stop objects. |
| `Box` | `width` and `height` for contacts. With `solid` it is a wall. |
| `Shape` | Draws a figure without a picture: `form` `rect`, `circle` (as wide as `width`), `line` (down to the right) or `line-up`, in `color`, or `mono` on a one-colour screen. |
| `Layer` | `order`: a higher number is drawn later; 0 without this component. `move_x`, `move_y`: how much of the camera's way it moves, in percent; less than 100 looks far away. `repeat_x`, `repeat_y`: side by side over the whole screen. |
| `Particles` | Dots that fly out of the middle of the object at an `event`: `start`, `touch`, `remove`, `press`, `always` (`count` in a second) or `script` (`world.emit(actor)`). `direction`: 0 right, 90 up. At most 64 live at once. |
| `Background` | The color of the scene behind everything, with its own `mono` color. One per scene. |
| `Fade` | Closes the scene and opens it again: `curtain` or `blinds`, each way in `time` ms. The game stands still while it closes. One per scene. |
| `Sound` | Plays a sample or a song at an `event`: `start`, `touch`, `remove`, `press`. `volume` is 0 to 15, `pan` -100 (left) to 100 (right). `repeat` plays a sample again and again until the scene ends. `action`: `stop` stops the asset instead. A song that plays already goes on in the next scene. In code: `scene::play(asset, volume, pan)`, `scene::stop(asset)`. |
| `Camera` | The view follows its `object` inside the level. One per scene. |
| `Exit` | Takes `object` to the scene `target` when it is in the box, or when it also presses `button`. It arrives at the object `entry`. Its `state` becomes `world.carry`. |
| `Entry` | The `object` that an Exit brings here. |
| `Screen` | Fixes the object and its children to an `anchor` of the screen: menus and counters. |
| `Text` | `text` or its key in `strings`, `color`, `align`. `{}` shows the `state` of `object`. |
| `Button` | Focus moves with the direction buttons, A opens `target` and calls the `press` hook. `first` gets the focus first. |

`world.move(actor, dx, dy)` goes up to the first obstacle and returns the sides
that were hit. `world.grounded(actor)` tells whether it stands on something.
The sides of a level are walls; its top and bottom are open.
`world.restart()` starts the scene again with the same `carry`.

An instance changes values of its prefab in `overrides`: component ID to the
fields that differ. Everything else follows the prefab.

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

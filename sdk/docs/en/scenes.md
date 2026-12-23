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

- `runtime.spare` is the number of extra actor slots per level, for objects that
  appear during the game. It defaults to 0, or to 16 when a prefab can appear.
- `runtime.values` holds the numbers of the whole game by name: `{"coins":
  {"start": 0, "save": true}}`. See [Numbers of the game](#numbers-of-the-game).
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
  Fields can also hold assets, scenes and prefabs: `sprite`, `sound`, `music`,
  `scene` and `prefab` with the functions of the same names. An empty one gives null, and `play`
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
| `Tiles` | A layer of `rows` with comma-separated tile numbers, -1 for none. Numbers in `solid` stop objects, those in `through` only what falls on them. `moving`: `tile` shows `count` pictures from its own one on, `ms` each. With `changes` a script may put other tiles. |
| `Box` | `width` and `height` for contacts. With `solid` it is a wall, with `through` a floor one can jump up through. `tag` is a name for others; with `touches` the object notices only objects with that tag. |
| `Body` | Moves the object by its speed, in pixels a second: `speed_x`, `speed_y`, `gravity` (every second), `fall` (the fastest it falls, 0 for no limit). It stops at walls and floors; `turn` sends it back from a wall, `ledges` also from the end of the ground, `bounce` is the percent of the speed it leaves the floor with. `face` mirrors the sprite. Needs a `Box`. |
| `Path` | Goes `x`, `y` away from its place in `time` ms and waits `wait` ms: `back` and forth, in a `loop` or `once`. A `solid` or `through` Box carries what stands on it. |
| `Life` | Takes the object away after `time` ms, `outside` the view, when its Body hits a `wall`, or on `touch`. |
| `Spawner` | Makes an object from a `prefab` of one object at an `event`: `start`, `touch`, `remove`, `press` or `every` so many ms, `x`, `y` away. A mirrored object sends it the other way. |
| `Count` | Adds `amount` to a `value` of the game at an `event`, or sets it (`action`: `add`, `set`). |
| `Condition` | The object is in the scene only while a `value` is `at-least`, `less` than or `equal` to `amount`. With several all must be true. |
| `Shape` | Draws a figure without a picture: `form` `rect`, `circle` (as wide as `width`), `line` (down to the right) or `line-up`, in `color`, or `mono` on a one-colour screen. |
| `Layer` | `order`: a higher number is drawn later; 0 without this component. `move_x`, `move_y`: how much of the camera's way it moves, in percent; less than 100 looks far away. `repeat_x`, `repeat_y`: side by side over the whole screen. |
| `Particles` | Dots that fly out of the middle of the object at an `event`: `start`, `touch`, `remove`, `press`, `always` (`count` in a second) or `script` (`world.emit(actor)`). `direction`: 0 right, 90 up. At most 64 live at once. |
| `Background` | The color of the scene behind everything, with its own `mono` color. One per scene. |
| `Fade` | Closes the scene and opens it again: `curtain` or `blinds`, each way in `time` ms. The game stands still while it closes. One per scene. |
| `Sound` | Plays a sample or a song at an `event`: `start`, `touch`, `remove`, `press`. `volume` is 0 to 15, `pan` -100 (left) to 100 (right). `repeat` plays a sample again and again until the scene ends. `action`: `stop` stops the asset instead. A song that plays already goes on in the next scene. In code: `scene::play(asset, volume, pan)`, `scene::stop(asset)`. |
| `Camera` | The view follows its `object` inside the level. `smooth`: the ms it takes to come near; `free_x`, `free_y`: the object moves that far without it. One per scene. |
| `Exit` | Takes `object` to the scene `target` when it is in the box, or when it also presses `button`. It arrives at the object `entry`. Its `state` becomes `world.carry`. |
| `Entry` | The `object` that an Exit brings here. |
| `Screen` | Fixes the object and its children to an `anchor` of the screen: menus and counters. |
| `Text` | `text` or its key in `strings`, `color`, `align`. `{}` shows the `state` of `object`, `{coins}` a number of the game. |
| `Button` | Focus moves with the direction buttons, A opens `target` and calls the `press` hook. `first` gets the focus first. |

`world.move(actor, dx, dy)` goes up to the first obstacle and returns the sides
that were hit. `world.grounded(actor)` tells whether it stands on something.
The sides of a level are walls; its top and bottom are open.
`world.restart()` starts the scene again with the same `carry`.

An instance changes values of its prefab in `overrides`: component ID to the
fields that differ. Everything else follows the prefab.

## 3D

A game with 3D scenes is for color consoles only: `"display": ["color"]` and
`"requires": {"features": ["3d"]}` in `game.json`. An object is in 3D when it or one of its
parents has a `Position3D`; the looks, boxes and movement of flat objects do not work with it.
Texts, buttons, sprites and shapes of other objects are drawn over the 3D, those with a
`Layer` below 0 behind it. Events, scripts, `Count`, `Condition`, `Life`, `Spawner`, `Sound` and
`Exit` work as usual. +X is right, +Y up, +Z forward.

| Component | What it does |
| --- | --- |
| `Position3D` | `x`, `y`, `z` and the turn `yaw` (90 looks right), `pitch` (90 looks up), `roll` in degrees, from the parent. |
| `Model` | A model `asset` in `scale` percent. With `shadow` it casts one. |
| `Box3D` | `width`, `height`, `depth` around `x`, `y`, `z` from the place of the object. `solid`, `tag` and `touches` are as in `Box`. It stays along the axes; at 90 degrees it turns with the object. |
| `Spin` | Turns the object by `yaw`, `pitch` and `roll` degrees a second. |
| `Camera3D` | What the player sees. With an `object` it keeps its distance to it, with `turn` also behind its back, `smooth` ms late. `horizon` is the row of the middle of the view, 60 of 120. One per scene, always needed. |
| `Light3D` | The sun: where it stands (`yaw`, `pitch`), its `intensity` and the `ambient` light, 0 to 255. `shadow`: `none`, `floor` (cheap, flat at the height `floor`) or `map` (falls on everything), `strength` 0 to 255. One per scene. |

Scripts include `<arclet/scene3d.h>`. `actor.place` is where the object is: `x`, `y`, `z`,
`yaw`, `pitch`, `roll`.

- `move(world, actor, dx, dy, dz)` goes up to the first solid box and returns the sides that
  were hit. `walk(world, actor, ahead, aside)` goes where the object looks and
  `turn(world, actor, speed)` turns it, both by a speed in a second.
- `fall(world, actor, gravity)` pulls it down each frame; `actor.vy = 120` when
  `grounded(world, actor)` is a jump.
- `distance3(a, b)` is in units. `under(world, x, y)` is the object at a point of the screen.
- A `draw` hook of an object in 3D runs inside the 3D frame and may draw more with `arc::r3d`.

## Numbers of the game

All scenes share the numbers in `runtime.values`. `Count`, `Condition` and `Text`
use them without code, a script with `world.value("coins") += 1`. Those with
`save` are kept on the console when the scene changes and when the game ends;
`world.save()` keeps them now. `world.reset()` sets every number to its start:
call it for a new game. At most 64 numbers are saved.

## Movement and time in scripts

`actor.vx` and `actor.vy` are the speed of a `Body`; a script sets them and the
runtime moves the object after all update hooks. `actor.hit` tells which sides it
hit. `actor.drop = true` lets it fall through floors that stop only from above.
Without a `Body` use `world.move`.

- `actor.timer = 500` calls the `timer` hook once in 500 ms.
- `world.random(6)` gives 0 to 5. `world.distance(a, b)` is in pixels.
- `world.tile(layer, x, y)` is the number of the tile at a point of the level, -1
  for none. `world.setTile(layer, x, y, -1)` removes it when the layer `changes`.
- `world.shake(3, 200)` shakes the view by up to 3 pixels for 200 ms.
- `world.spawn(actor.prefab("bullet"), x, y)` makes an object from a prefab.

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

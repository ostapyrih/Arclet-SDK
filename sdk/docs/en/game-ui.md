# Game UI and images

Up to SDK payload 0.1.3 this kit was `arc::ui` in `<arclet/ui.h>`; change both names
when you move a game to 0.1.5.

Opt-in, header-only C++17 widgets for a game's existing Arclet canvas.
No firmware update or new Game ABI is needed. The game still owns screens,
palette, data, actions, pause/resume, frame timing and persistence.

## Try it

From the candidate Arclet-SDK checkout, with the existing CLI and SDK manager:

```sh
arclet sdk install 0.1.5 --from .
arclet build sdk/examples/ui-kit
arclet sim sdk/examples/ui-kit --display mono --frames 90
arclet sim sdk/examples/ui-kit --display color --window
```

Native builds are dual ESP32/ESP32-S3. In the demo, A opens the portrait
dialogue and B opens Pause; Pause contains Inventory, Settings and Restart.
On Color, inventory details are visible beside the list. On Mono, A opens the
selected item's detail screen. The same A/B and D-pad conventions apply.
The views use the logical 128×64/160×120 canvas, not physical panel pixels.

## Draw over the game

Draw the world first. A scoped painter uses screen coordinates, clipping and
a game-owned palette. It restores the state supplied by your game on exit;
the defaults are zero camera, unrestricted clip and the built-in main font.
If you need to continue drawing the world after UI, pass the previous camera,
clip and font explicitly. The ABI cannot read these back.

```cpp
#include <arclet/arclet.h>
#include <arclet/game_ui.h>

static constexpr arc::game_ui::Entry items[] = {{"Resume"}, {"Locked", false}, {"Settings"}};
arc::game_ui::ListState menu;  // keep as a game/screen member, not per draw
arc::game_ui::InputGate gate; // optional: enter(input) when changing screens

// After nextFrame(), and after drawing your game if needed:
const auto input = gate.update(arc::game_ui::Input::read(arc::sys()));
const auto event = menu.update(items,3,3,input);
if (event.action == arc::game_ui::Action::Activate) {
  // The game chooses what event.index does.
}
{
  arc::game_ui::Painter ui(arc::sys());
  ui.panel({12,8,104,46});
  menu.draw(ui,{16,11,96,30},items,3,10);
  ui.softkeys({16,43,96,8},"A Open","B Back");
}
// Submit exactly once, as you already do: arc::endFrame().
```

D-pad edge and repeat move focus; disabled items stay visible but are skipped.
A/B act only on a press edge; B takes priority even if A is pressed together.
A opens, B goes back. A confirmation starts on Cancel; clearing a run or save
requires explicitly selecting Yes and then pressing A. Reset the Confirm object
each time you reopen it. Widgets do not intercept HOME, start a second loop or
wait for a frame. Optional helpers: Toggle, Steps (integer steps), meter
(progress or health), icons, clipped text and softkeys.

## Touch

On a console with a touch panel `Input::read` also has the finger, in canvas pixels
(`input.touch`); without one it stays zero, so one code path serves both. Give a widget the
rectangle that it is drawn in, and it works by finger as well:

```cpp
const arc::game_ui::Rect area{16,11,96,30};
const auto input = gate.update(arc::game_ui::Input::read(arc::sys())).softkeys({16,43,96,8});
const auto event = menu.update(items,3,area,10,input);   // later: menu.draw(ui,area,items,3,10)
```

| Call | By finger |
|---|---|
| `ListState::update(rows, count, area, row_h, input)` | a touch focuses a row, a tap activates it, a drag scrolls |
| `Confirm::update(input, area)` | a tap answers |
| `Toggle::update(input, area)` | a tap turns it |
| `Steps::update(input, area)` | the slider follows the finger |
| `Input::softkeys(area)` | a tap on the left or the right half is A or B |
| `Input::on(area)`, `Input::tap(area)` | for what the game draws itself |

A tap counts when the finger is lifted. `InputGate` also holds back the finger that opened a
screen until it is lifted. Make rows and buttons at least 14 canvas pixels high on Color
where you can: that is about 6 mm on a 3.2" display. Every screen must stay usable with
buttons, because most consoles have no touch panel; `"uses": {"pointer": true}` in
`game.json` says that the game has touch controls.

## Images

An assets.json entry builds two indexed sprites with their final **logical**
pixel sizes. Draw the generated Image inside the rectangle you want; it is
centered and clipped, not rescaled at runtime.

```json
{"type":"image","name":"pilot","file":"art/pilot.png","size":[44,46],
 "fit":"contain","mono_file":"art/pilot-mono.png","mono_size":[29,28],
 "mono_colors":[0,7]}
```

- contain preserves aspect ratio and uses transparent padding; cover fills
  the box and clips the centered crop; stretch explicitly distorts to fit.
  All use nearest-neighbor sampling. Set mono_fit to override the Mono fit.
- Default color depth is 4 bpp. For Color256 give bpp: 8. Colors map to the
  game's palette as declared in assets.json, or the built-in palette. Apply
  your custom palette with gfx_palette before drawing. Palette index 15 (4
  bpp) or 255 (8 bpp) is reserved for this asset's transparency; opaque pixels
  never map to it. PNG alpha below 128 becomes transparent.
- Mono is always 4 bpp. Without mono_file it is derived: light
  parts are lit and a dark figure keeps a lit edge. mono_threshold (1–255)
  splits by brightness instead. Set mono_dither to true
  for ordered dither on backgrounds; leave it off for icons. An authored
  Mono override uses the same 2-color mapping without dither. mono_colors
  selects dark/light entries of the active palette; choose high contrast.
- All transformations happen during build. Both variants are stored in the
  package (4 bpp costs ceil(width/2) × height bytes per variant, before
  sprite metadata). There is no PNG decoder, texture allocation or extra
  framebuffer on the device.

All APIs above are game-only and do not grant launcher, settings-system or
other privileged OS capabilities.

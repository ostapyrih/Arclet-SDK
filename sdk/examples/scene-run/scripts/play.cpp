#include "scene_data.h"
namespace {
using namespace arc::scene;
void enter(World &w, Actor &a) {
  a.width = a.height = 8;
  if (Actor *goal = w.reference(a, "target")) {
    goal->width = goal->height = 10;
    arc::sys().core->log("LEVEL fresh");
  }
}
void update(World &w, Actor &a) {
  if (arc::pressed(ARC_BTN_B)) w.go("menu", a.state);
  if (!a.boolean("enabled")) return;
  if (arc::pressed(ARC_BTN_A)) a.x = 88;
  int dx = int(arc::held(ARC_BTN_RIGHT)) - int(arc::held(ARC_BTN_LEFT));
  int x = a.x + dx * a.integer("speed");
  if (x >= 0 && x <= 120) a.x = x;
}
void touch(World &w, Actor &a, Actor &other) {
  if (&other != w.reference(a, "target")) return;
  w.remove(other);
  if (w.spawn("goal", 108, 48)) {
    ++a.state;
    arc::sys().core->log("CONTACT collected");
  }
}
void drawPlayer(World &, Actor &a) {
  arc::rect(a.x, a.y, 8, 8, 7);
  arc::text(a.state ? "B  MENU" : "A  CATCH", 4, 4, 7);
}
void leave(World &, Actor &) { arc::sys().core->log("LEVEL exit"); }
}
const arc::scene::Behaviour game_scripts::Player = {enter, update, touch, nullptr, nullptr, drawPlayer, leave};

#include "scene_data.h"
#include <stdio.h>
namespace {
using namespace arc::scene;
void enter(World &w, Actor &) {
  char msg[40];
  snprintf(msg, sizeof msg, "MENU score=%d", int(w.carry));
  arc::sys().core->log(msg);
}
void update(World &w, Actor &a) {
  if (arc::pressed(ARC_BTN_A)) w.go(a.scene("play"));
}
void drawMenu(World &w, Actor &) {
  char msg[40];
  snprintf(msg, sizeof msg, "SCORE %d", int(w.carry));
  arc::text(msg, 64, 15, 7, ARC_ALIGN_CENTER);
  arc::text("A  PLAY", 64, 35, 7, ARC_ALIGN_CENTER);
}
}
const arc::scene::Behaviour game_scripts::Menu = {enter, update, nullptr, nullptr, nullptr, drawMenu};

// 3D of scenes without a driver: places, solid boxes, falling, the camera, and what is freed.
#include <arclet/scene3d.h>
#include "fake_sys.h"
#include <cassert>
#include <cstdlib>
#include <cstring>

const ArcSys *arc_sys;
using namespace arc::scene;
static FakeSys api;
static int allocs, meshes, textures, begun, ended, drawn, met;
static ArcView3 view;
static ArcDraw3 last;
static uint32_t shadows;
static int filled;

static void touch(World &, Actor &, Actor &) { ++met; }

int main() {
  arc_sys = &api.sys;
  api.core.log = [](const char *) {};
  api.memory.alloc = [](size_t n, int) -> void * { ++allocs; return malloc(n); };
  api.memory.free = [](void *p) { --allocs; free(p); };
  api.core.random32 = []() -> uint32_t { return 77; };
  api.gfx.width = [] { return 160; };
  api.gfx.height = [] { return 120; };
  api.gfx.clear = [](uint32_t) {};
  api.gfx.camera = [](int, int) {};
  api.gfx.end_frame = [] {};
  api.gfx.fill_rect = [](int, int, int, int, uint32_t) { ++filled; };
  static ArcR3dApi r3d{};
  api.sys.r3d = &r3d;
  r3d.texture = [](const ArcTexture3 *) -> int32_t { return ++textures; };
  r3d.mesh = [](const ArcMesh3 *m) -> int32_t { assert(m->materials[0].texture == 1); return 100 + ++meshes; };
  r3d.release = [](int32_t h) { h > 100 ? --meshes : --textures; };
  r3d.begin = [](const ArcView3 *v) -> int32_t { ++begun; view = *v; return 0; };
  r3d.draw = [](int32_t, const ArcDraw3 *d) -> int32_t { ++drawn; last = *d; return 0; };
  r3d.shadow = [](const ArcShadow3 *s) -> int32_t { shadows = s->kind; return 0; };
  r3d.end = [](int, int) -> int32_t { ++ended; return 0; };

  static const uint16_t pixels[] = {0xffff};
  static const arc::r3d::Texture paint{pixels, 1, 1};
  static const ArcVertex3 corners[3]{};
  static const ArcFace3 faces[] = {{0, 1, 2, 0}};
  static const ArcMaterial3 materials[1]{};
  static const ArcTexture3 *const paints[] = {&paint};
  static const arc::r3d::Model model{corners, faces, materials, paints, 3, 1, 1};

  const Box3 body{10, 20, 10, 0, 10, 0, false}, ground{200, 10, 200, 0, -5, 0, true}, wall{10, 40, 30, 0, 20, 0, true};
  const Camera3 eyes{0, 0, true, 60}, still{-1, 0, false, 50};
  const Space hero_at{{0, 30, 0, 0, 0, 0, {}}, &model, &body, {0, 0, 0}, true};
  const Space ground_at{{0, 0, 0, 0, 0, 0, {}}, nullptr, &ground, {0, 0, 0}, true};
  const Space wall_at{{40, 0, 0, 0, 0, 0, {}}, &model, &wall, {90, 0, 0}, false};
  const Space eye_at{{0, 50, -100, 0, -20, 0, {}}, nullptr, nullptr, {0, 0, 0}, true, &eyes};
  const Space top_at{{0, 200, 0, 0, -90, 0, {}}, nullptr, nullptr, {0, 0, 0}, true, &still};
  const Camera flat{-1, 0, 0, 0};
  const Shape block{Form::Rect, true, 3, 3, 9, 9};
  Parts hero, floor, side, eye, top, plain, words;
  top.space = &top_at; plain.camera = &flat; plain.shape = &block; words.shape = &block;
  hero.space = &hero_at; floor.space = &ground_at; side.space = &wall_at; eye.space = &eye_at;
  const Behaviour feels{nullptr, nullptr, nullptr, touch};
  const Script feels_s[] = {{&feels, nullptr, 0}};
  const Definition things[] = {{"hero",feels_s,nullptr, nullptr, &hero, 0, 0, 0, 0,1, 0, true},
                               {"ground",nullptr,nullptr, nullptr, &floor, 0, 0, 0, 0, 0, 0, true},
                               {"wall",nullptr,nullptr, nullptr, &side, 0, 0, 0, 0, 0, 0, true},
                               {"eye",nullptr,nullptr, nullptr, &eye,0,0,0,0,0,0,true},
                               {"top",nullptr,nullptr,nullptr,&top,0,0,0,0,0,0,true},
                               {"plain",nullptr,nullptr,nullptr,&plain,20,30,0,0,0,0,true},
                               {"words",nullptr,nullptr,nullptr,&words,0,0,0,0,0,1,true}};
  static const arc::r3d::Model *const models[] = {&model};
  static const arc::r3d::Texture *const maps[] = {&paint};
  Depth depth{models, maps, 1, 1, {{0, 1, 0}, 200, 50}, Shade3::Map, 100, 0, 5};
  Level level{"space", things, 7, 3, 0, 0};
  level.depth = &depth;
  World w{&level, 1, 1};
  w.engine3 = &space3::engine;
  assert(w.load(0, 0) && meshes == 1 && textures == 1);
  Actor &a = w.actors[0];
  assert(a.place->y == 30 && w.actors[3].place->z == -100);

  // Falls onto the ground and stands there; a jump leaves it.
  w.elapsed = 50;
  assert(!grounded(w, a));
  for (int i = 0; i < 60; ++i) fall(w, a, 300);
  assert(a.place->y == 0 && grounded(w, a) && a.vy == 0 && a.hit & HitBottom);
  a.vy = 100;
  fall(w, a, 300);
  assert(a.place->y > 0 && !grounded(w, a));
  a.place->y = 0;
  a.vy = a.pull = 0;

  // A wall stops it on its way to the right, and it still goes along the wall.
  assert(move(w, a, 100, 0, 7) == HitRight && a.place->x == 30 && a.place->z == 7);
  assert(move(w, a, -30, 0, -7) == 0 && a.place->x == 0 && a.place->z == 0);
  // It turns right and walks there: 90 degrees is +X.
  a.place->yaw = 90;
  for (int i = 0; i < 4; ++i) walk(w, a, 50);
  assert(a.place->x == 10 && a.place->z == 0);
  assert(distance3(a, w.actors[2]) == 30);
  int32_t x = 0, y = 0, z = 100;
  Turn3(0, 90).apply(x, y, z);
  assert(x == 0 && y == 100 && z == 0);  // up

  // The camera keeps its distance, also behind a hero who turned.
  a.place->x = 0;
  w.frame(33, 0, false);
  assert(begun == 1 && ended == 1 && drawn == 2 && shadows == ARC_SHADOW3_MAP);
  assert(last.flags & ARC_DRAW3_NO_SHADOW && last.tag == 3 && view.horizon == 60 && view.clear == 5);
  assert(view.camera.position.x == -100 && view.camera.position.y == 20 && view.camera.yaw == 90 && view.camera.pitch == -20);
  assert(w.actors[2].place->yaw == 2);  // 90 degrees a second for 33 ms

  // Boxes that overlap make a contact; standing on one does not. A hidden object is not drawn.
  assert(met == 0);
  a.place->x = 35;
  a.visible = false;
  w.frame(33, 0, false);
  assert(met == 1 && drawn == 3);
  // Through the flat camera the driver has nothing to do, and the flat world is there.
  filled = 0;
  w.frame(33, 0, false);
  assert(filled == 1 && w.deep);  // only what is on the screen
  const int before = begun, turned = w.actors[2].place->yaw;
  assert(w.look(w.actors[5]) && !w.deep);
  filled = 0;
  w.frame(33, 0, false);
  assert(begun == before && filled == 2 && w.camera_x == 20 - 80 && w.actors[2].place->yaw != turned);
  w.awake3d = false;
  const int stopped = w.actors[2].place->yaw;
  w.frame(33, 0, false);
  assert(w.actors[2].place->yaw == stopped);
  assert(w.look(w.actors[4]) && w.deep);
  w.frame(33, 0, false);
  assert(begun == before + 1 && view.camera.position.y == 200 && view.horizon == 50);
  Space *own = a.get<Space>();
  assert(own && own != &hero_at);
  own->spin[0] = 10;
  w.unload();
  assert(!allocs && !meshes && !textures);
}

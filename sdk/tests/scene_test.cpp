#include <arclet/scene.h>
#include "fake_sys.h"
#include <cassert>
#include <cstdlib>

const ArcSys *arc_sys;
using namespace arc::scene;
static unsigned allocs, creates, destroys, updates, contacts, releases;
static bool fail;
static const ArcSprite sprite{};
static void create(World &w, Actor &a) {
  ++creates;
  assert(w.reference(a,"target") == w.actors+1);
  assert(a.integer("dx")==1 && a.boolean("on"));
  a.width = a.height = 2;
  w.actors[1].width = w.actors[1].height = 2;
}
static void update(World &, Actor &a) { ++updates; a.x += a.integer("dx"); }
static void contact(World &w, Actor &a, Actor &b) {
  ++contacts;
  w.remove(b);
  assert(w.reference(a,"target")==nullptr);
  assert(w.spawn("goal", 18, 30));
  assert(!w.spawn("goal", 40, 0));
}
static void leave(World &, Actor &) { ++destroys; }

int main() {
  FakeSys api;
  arc_sys = &api.sys;
  api.memory.alloc = [](size_t bytes,int) -> void * {
    assert(!allocs);
    if (fail) return nullptr;
    ++allocs;
    return malloc(bytes);
  };
  api.memory.free = [](void *p) { --allocs; free(p); };
  api.gfx.clear = [](uint32_t){};
  api.gfx.end_frame = [](){};
  api.gfx.image = [](const ArcSprite *) { return 7; };
  api.gfx.draw = [](int32_t,uint32_t,int,int,uint32_t){};
  api.gfx.release = [](int32_t id){ assert(id==7); ++releases; };
  const Behaviour hooks{create,update,contact,nullptr,leave};
  const Field params[] = {{"target",1,Kind::Object},{"dx",1,Kind::Int},{"on",1,Kind::Bool}};
  const Definition defs[] = {{"hero",&hooks,params,&sprite,&sprite,0,0,3,true},
                             {"goal",nullptr,nullptr,&sprite,&sprite,2,0,0,true}};
  const Route route[] = {{ARC_BTN_B,1}};
  const Level levels[] = {{"level",defs,route,2,1},{"menu",nullptr,nullptr,0,0}};
  World w{levels,2,1};
  assert(w.load(0,0) && creates==1);
  w.frame(33,0,true);
  assert(updates==1 && contacts==1 && !w.actors[2].alive());
  w.frame(33,ARC_BTN_B,true);
  assert(w.actors[2].alive() && w.pending==1 && !w.go("unknown"));
  assert(w.load(w.pending,7) && w.carry==7 && releases==1 && destroys==1);
  assert(!w.go("unknown") && w.go("level",42) && !w.go("menu"));
  assert(w.load(w.pending,w.nextCarry) && w.carry==42 && creates==2);
  assert(w.actors[0].x==0 && !w.actors[2].def);
  fail = true;
  assert(!w.load(1,0) && !allocs && destroys==2);
  fail = false;

  // A hidden object updates but shows nothing, so it registers no image.
  static unsigned drawn, ticks;
  const Behaviour ghost{nullptr,[](World &, Actor &){ ++ticks; },nullptr,[](World &, Actor &){ ++drawn; }};
  const Definition one[] = {{"ghost",&ghost,nullptr,&sprite,&sprite,0,0,0,false}};
  const Level dark[] = {{"dark",one,nullptr,1,0}};
  World night{dark,1,0};
  assert(night.load(0,0));
  night.frame(33,0,false);
  assert(ticks==1 && drawn==0 && night.actors[0].image==0);
  night.actors[0].visible = true;
  night.frame(33,0,false);
  assert(ticks==2 && drawn==1 && night.actors[0].image==7);
  night.unload();
  w.unload();
}

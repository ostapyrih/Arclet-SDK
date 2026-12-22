#include <arclet/scene.h>
#include "fake_sys.h"
#include <cassert>
#include <cstdlib>

const ArcSys *arc_sys;
using namespace arc::scene;
static FakeSys api;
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

static int32_t tilesDrawn, cameraX, cameraY, frameDrawn;
static uint32_t flipDrawn;
static char written[96];
static const ArcSample *heard;
static const ArcSong *song;
static int panned, louder, stopped, begun;
static uint32_t channel;

static void sounds() {
  static const ArcSample hum{}, step{};
  static const ArcSong tune{}, other{};
  const Cue cues[] = {{Event::Start,&hum,nullptr,9,-40,true,false},{Event::Start,nullptr,&tune,7,0,false,false}};
  const Cue quiet[] = {{Event::Start,nullptr,&tune,3,0,false,false},{Event::Start,&hum,nullptr,0,0,false,true}};
  Parts loud, next;
  loud.cues = cues; next.cues = quiet; loud.cue_count = next.cue_count = 2;
  const Definition one[] = {{"a",nullptr,nullptr,nullptr,nullptr,&loud,0,0,0,0,0,0,true}};
  const Definition two[] = {{"b",nullptr,nullptr,nullptr,nullptr,&next,0,0,0,0,0,0,true}};
  const Level levels[] = {{"one",one,nullptr,1,0,-1,0,0},{"two",two,nullptr,1,0,-1,0,0}};
  World w{levels,2,0};
  assert(w.load(0,0) && heard!=&hum && heard->loop==1 && panned==-40);
  const uint32_t kept = channel;
  assert(song==&tune && louder==7 && begun==1);
  for (int i=0; i<4; ++i) { arc::scene::play(&step); assert(heard==&step && channel!=kept && panned==0); }
  stopped = 0;
  assert(w.load(1,0) && stopped==1);          // the end of the scene ends what repeats
  assert(begun==1 && louder==3);              // the same song goes on, with the new volume
  arc::scene::stop(&other);
  assert(song==&tune);
  arc::scene::play(&other);
  assert(song==&other && begun==2);
  arc::scene::stop(&other);
  assert(!song);
  arc::scene::play(&other);
  assert(begun==3);
  arc::scene::stop(&other);
  w.unload();
}

static int strips, dots, covered, lastColor, cleared, drawn[8], drawings;
static void graphics() {
  static const ArcSprite art{8,8,4,0,3,nullptr};
  const Layer behind{-1,50,0,true,false}, above{2,100,100,false,false};
  const Shape block{Form::Rect,true,9,5,6,4};
  const Burst dust[] = {{Emit::Script,5,2,9,400,60,90,60,100}, {Emit::Always,30,1,8,100,10,0,360,0}};
  Parts back, front, spray;
  const auto saved = api.gfx;
  back.layer = &behind; front.layer = &above; front.shape = &block;
  spray.bursts = dust; spray.burst_count = 2;
  // Listed first but drawn last.
  const Definition one[] = {{"front",nullptr,nullptr,nullptr,nullptr,&front,4,4,0,0,0,0,true},
                            {"back",nullptr,nullptr,&art,&art,&back,0,0,0,0,0,0,true,2,true},
                            {"spray",nullptr,nullptr,nullptr,nullptr,&spray,60,30,0,0,0,0,true}};
  const Level levels[] = {{"one",one,nullptr,3,0,-1,0,0,9,12,true,300,1,false}, {"two",one,nullptr,1,0,-1,0,0}};
  World w{levels,2,0};
  api.gfx.clear = [](uint32_t c){ cleared = int(c); };
  api.gfx.draw = [](int32_t,uint32_t frame,int x,int,uint32_t flags){ frameDrawn = frame; flipDrawn = flags; if (drawings < 8) drawn[drawings] = x - cameraX; ++drawings; lastColor = -1; };
  api.gfx.fill_rect = [](int,int,int width,int h,uint32_t c){
    if (width == 128) { ++strips; covered += h; } else if (width <= 2) ++dots; else lastColor = int(c); };
  assert(w.load(0,0) && w.particles);
  strips = dots = covered = drawings = 0;
  w.camera_x = 0;
  w.frame(100,0,true);
  assert(cleared==12 && frameDrawn==2 && flipDrawn==ARC_FLIP_X);
  assert(drawings==16 && drawn[0]==0 && lastColor==5);    // side by side, and under the front one
  assert(strips==2 && covered>=42 && covered<=44);        // two thirds are still closed
  assert(dots==3);                                        // 30 in a second
  w.emit(w.actors[2]);
  dots = 0;
  w.frame(100,0,true);
  assert(dots>=5);
  w.frame(100,0,true);
  strips = 0;
  w.frame(400,0,true);
  assert(!strips);
  assert(w.go("two") && !w.ready());
  w.frame(100,0,true);
  assert(strips==2 && !w.ready());
  covered = 0;
  w.frame(300,0,true);
  assert(covered>=64 && w.ready() && w.load(w.pending,0) && !w.particles && !w.opening);
  assert(w.go("one") && w.ready());
  assert(World::sine(90)==256 && World::sine(0)==0 && World::sine(-90)==-256 && World::sine(30)==128);
  w.unload();
  api.gfx = saved;
}

static void tiles() {
  static const Behaviour hero{};
  static const uint8_t map[] = {255,255,255,255, 255,255,1,255, 0,0,0,0}, solid[32] = {3};
  static const Tiles ground{&sprite,&sprite,{4,3,8,8,map},solid};
  static const Exit door{1,ARC_BTN_UP,0,0};
  Parts layer, wall, way, entry;
  layer.tiles = &ground; wall.solid = true; way.exit = &door; entry.arrives = 1;
  const Definition one[] = {
    {"hero",&hero,nullptr,nullptr,nullptr,nullptr,0,8,8,8,0,0,true},
    {"ground",nullptr,nullptr,nullptr,nullptr,&layer,0,0,0,0,0,0,true},
    {"crate",nullptr,nullptr,nullptr,nullptr,&wall,24,8,8,8,0,0,true},
    {"door",nullptr,nullptr,nullptr,nullptr,&way,0,0,8,16,0,0,true}};
  const Definition two[] = {
    {"entry",nullptr,nullptr,nullptr,nullptr,&entry,50,60,0,0,0,0,true},
    {"hero",&hero,nullptr,nullptr,nullptr,nullptr,0,0,8,8,0,0,true}};
  const Level levels[] = {{"one",one,nullptr,4,0,0,32,24},{"two",two,nullptr,2,0,1,400,300}};
  World w{levels,2,1};
  assert(w.load(0,0));
  Actor &a = w.actors[0];
  assert(a.is(hero) && w.grounded(a));
  assert(w.move(a,20,0)==HitRight && a.x==8);       // tile 1 at column 2
  assert(w.move(a,-20,0)==HitLeft && a.x==0);       // the side of the level
  assert(w.move(a,0,-4)==0 && !w.grounded(a));
  assert(w.move(a,0,50)==HitBottom && a.y==8);
  a.x = 24; a.y = -20;
  assert(w.move(a,0,50)==HitBottom && a.y==0);      // the crate
  w.remove(w.actors[2]);
  assert(w.move(a,0,50)==HitBottom && a.y==8);
  a.x = 0;
  w.frame(33,0,false);
  assert(w.pending<0 && tilesDrawn==1 && w.camera_x==(32-128)/2 && w.camera_y==24-64);
  a.state = 5;
  w.frame(33,ARC_BTN_UP,false);
  assert(w.pending==1 && w.nextEntry==0 && w.nextCarry==5);
  assert(w.load(w.pending,w.nextCarry,w.nextEntry));
  assert(w.actors[1].x==50 && w.actors[1].y==60 && w.actors[1].state==5);
  assert(w.camera_x==0 && w.camera_y==32);
  w.actors[1].x = 390; w.look();
  assert(w.camera_x==400-128);
  w.unload();
}

static void animation() {
  static const uint16_t still[] = {0}, run[] = {1,2}, hit[] = {3,4};
  static const ArcSample step{};
  static const Clip clips[] = {{"idle",&sprite,&sprite,still,1,100,true,When::Still,-1,nullptr},
                               {"run",&sprite,&sprite,run,2,100,true,When::Moving,-1,&step},
                               {"hit",&sprite,&sprite,hit,2,50,false,When::Never,0,nullptr}};
  Parts p; p.clips = clips; p.clip_count = 3;
  const Definition defs[] = {{"hero",nullptr,nullptr,nullptr,nullptr,&p,0,0,0,0,0,0,true}};
  const Level levels[] = {{"one",defs,nullptr,1,0,-1,0,0}};
  World w{levels,1,0};
  assert(w.load(0,0));
  Actor &a = w.actors[0];
  w.frame(33,0,false);
  assert(a.clip==0 && frameDrawn==0);
  a.x = 2; a.flip = true; heard = nullptr;
  w.frame(33,0,false);
  assert(a.clip==1 && frameDrawn==1 && flipDrawn==ARC_FLIP_X && heard==&step);
  a.x = 4; w.frame(100,0,false); assert(frameDrawn==2);
  a.x = 6; w.frame(100,0,false); assert(frameDrawn==1);
  assert(w.animate(a,"hit") && !w.animate(a,"none"));
  a.x = 8; w.frame(10,0,false); assert(frameDrawn==3);
  a.x = 9; w.frame(50,0,false); assert(frameDrawn==4);
  w.frame(50,0,false); assert(a.clip==0 && !a.held);
  w.unload();
}

static void screens() {
  static int presses;
  static const Behaviour menu{nullptr,nullptr,nullptr,nullptr,nullptr,[](World &, Actor &){ ++presses; }};
  static const Label score{"Score {}!",nullptr,0,7,ARC_ALIGN_CENTER,0}, word{"Go",nullptr,0,7,ARC_ALIGN_LEFT,-1};
  static const Button first{-1,true}, second{0,false};
  Parts a, b, c;
  a.label = &score; b.label = c.label = &word; b.button = &second; c.button = &first;
  const Definition defs[] = {
    {"score",nullptr,nullptr,nullptr,nullptr,&a,0,2,0,0,0,OnScreen+1,true},
    {"lower",&menu,nullptr,nullptr,nullptr,&b,0,20,40,12,0,OnScreen+4,true},
    {"upper",&menu,nullptr,nullptr,nullptr,&c,0,0,40,12,0,OnScreen+4,true}};
  const Level levels[] = {{"menu",defs,nullptr,3,0,-1,0,0}};
  World w{levels,1,0};
  assert(w.load(0,0));
  assert(w.actors[0].x==64 && w.actors[0].y==2 && w.actors[1].y==52);
  w.actors[0].state = -120;
  w.actors[1].visible = w.actors[2].visible = false;
  w.frame(33,ARC_BTN_A,false);
  assert(!strcmp(written,"Score -120!") && presses==0);
  w.actors[1].visible = w.actors[2].visible = true;
  w.frame(33,ARC_BTN_A,false);
  assert(w.focus==2 && presses==1 && w.pending<0);
  w.frame(33,ARC_BTN_UP,false); assert(w.focus==2);
  w.frame(33,ARC_BTN_DOWN,false); assert(w.focus==1);
  w.frame(33,ARC_BTN_A,false); assert(presses==2 && w.pending==0);
  w.unload();
}

int main() {
  arc_sys = &api.sys;
  api.memory.alloc = [](size_t bytes,int) -> void * {
    assert(allocs < 2);
    if (fail) return nullptr;
    ++allocs;
    return malloc(bytes);
  };
  api.memory.free = [](void *p) { --allocs; free(p); };
  api.core.random32 = []() -> uint32_t { return 77; };
  api.gfx.clear = [](uint32_t){};
  api.gfx.end_frame = [](){};
  api.gfx.image = [](const ArcSprite *) { return 7; };
  api.gfx.draw = [](int32_t,uint32_t frame,int,int,uint32_t flags){ frameDrawn = frame; flipDrawn = flags; };
  api.gfx.camera = [](int x,int y){ cameraX = x; cameraY = y; };
  api.gfx.tilemap = [](int32_t,const ArcTilemap *,int,int){ ++tilesDrawn; };
  api.gfx.width = []{ return 128; };
  api.gfx.height = []{ return 64; };
  api.gfx.rect = api.gfx.fill_rect = [](int,int,int,int,uint32_t){};
  api.text.draw = [](const char *s,int,int,uint32_t,uint32_t){ strcpy(written,s); return 0; };
  api.audio.sample = [](uint32_t ch,const ArcSample *s,uint32_t volume){ heard = s; channel = ch; louder = int(volume); };
  api.audio.stop = [](uint32_t){ ++stopped; };
  api.audio.pan = [](uint32_t,int32_t pan){ panned = pan; };
  api.audio.music_mix = [](uint32_t volume,int32_t){ louder = int(volume); };
  api.audio.music_play = [](const ArcSong *s){ song = s; ++begun; };
  api.audio.music_stop = []{ song = nullptr; };
  api.audio.music_playing = []{ return song ? 1 : 0; };
  api.gfx.release = [](int32_t id){ assert(id==7); ++releases; };
  const Behaviour hooks{create,update,contact,nullptr,leave};
  const Field params[] = {{"target",1,Kind::Object},{"dx",1,Kind::Int},{"on",1,Kind::Bool}};
  const Definition defs[] = {{"hero",&hooks,params,&sprite,&sprite,nullptr,0,0,0,0,3,0,true},
                             {"goal",nullptr,nullptr,&sprite,&sprite,nullptr,2,0,0,0,0,0,true}};
  const Route route[] = {{ARC_BTN_B,1}};
  const Level levels[] = {{"level",defs,route,2,1,-1,0,0},{"menu",nullptr,nullptr,0,0,-1,0,0}};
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
  const Definition one[] = {{"ghost",&ghost,nullptr,&sprite,&sprite,nullptr,0,0,0,0,0,0,false}};
  const Level dark[] = {{"dark",one,nullptr,1,0,-1,0,0}};
  World night{dark,1,0};
  assert(night.load(0,0));
  night.frame(33,0,false);
  assert(ticks==1 && drawn==0 && night.actors[0].image==0);
  night.actors[0].visible = true;
  night.frame(33,0,false);
  assert(ticks==2 && drawn==1 && night.actors[0].image==7);
  night.unload();
  w.unload();
  sounds();
  graphics();
  tiles();
  animation();
  screens();
}

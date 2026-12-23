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
static void ended(World &, Actor &) { ++destroys; }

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
  const Act cues[] = {{Do::Sound,Who::Self,-1,9,-40,1,&hum},{Do::Music,Who::Self,-1,7,0,0,&tune}};
  const Act quiet[] = {{Do::Music,Who::Self,-1,3,0,0,&tune},{Do::StopSound,Who::Self,-1,0,0,0,&hum}};
  const Event first{On::Start,2,Test::Least,-1,0,50,0,nullptr,cues}, second{On::Start,2,Test::Least,-1,0,50,0,nullptr,quiet};
  Parts loud, next;
  loud.events = &first; next.events = &second; loud.event_count = next.event_count = 1;
  const Definition one[] = {{"a",nullptr,nullptr,nullptr,&loud,0,0,0,0,0,0,true}};
  const Definition two[] = {{"b",nullptr,nullptr,nullptr,&next,0,0,0,0,0,0,true}};
  const Level levels[] = {{"one",one,1,-1,0,0},{"two",two,1,-1,0,0}};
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
  const Burst dust[] = {{false,5,2,9,400,60,90,60,100}, {true,30,1,8,100,10,0,360,0}};
  Parts back, front, spray;
  const auto saved = api.gfx;
  back.layer = &behind; front.layer = &above; front.shape = &block;
  spray.bursts = dust; spray.burst_count = 2;
  // Listed first but drawn last.
  const Definition one[] = {{"front",nullptr,nullptr,nullptr,&front,4,4,0,0,0,0,true},
                            {"back",nullptr,&art,&art,&back,0,0,0,0,0,0,true,0,2,true},
                            {"spray",nullptr,nullptr,nullptr,&spray,60,30,0,0,0,0,true}};
  const Level levels[] = {{"one",one,3,-1,0,0,9,12,true,300,1,false}, {"two",one,1,-1,0,0}};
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
  w.actors[2].enable(Particles_, false);
  w.actors[0].enable(Look_, false);
  lastColor = -2;
  w.frame(100,0,true);
  assert(lastColor==-1);                                   // the front one is off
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
  static const Behaviour hero{[](World &w, Actor &a){ w.arrive(a); }};
  static const Script hero_s[] = {{&hero,nullptr,0}};
  static const uint8_t map[] = {255,255,255,255, 255,255,1,255, 0,0,0,0}, solid[32] = {3};
  static const Tiles ground{&sprite,&sprite,{4,3,8,8,map},solid};
  static const Camera eye{0,0,0,0}, eye2{1,0,0,0};
  static const Spot far{"two","door"};
  Parts layer, wall, look, look2;
  layer.tiles = &ground; wall.solid = true; look.camera = &eye; look2.camera = &eye2;
  const Definition one[] = {
    {"hero",hero_s,nullptr,nullptr,nullptr,0,8,8,8,1,0,true},
    {"ground",nullptr,nullptr,nullptr,&layer,0,0,0,0,0,0,true},
    {"crate",nullptr,nullptr,nullptr,&wall,24,8,8,8,0,0,true},
    {"eye",nullptr,nullptr,nullptr,&look,0,0,0,0,0,0,true}};
  const Definition two[] = {
    {"door",nullptr,nullptr,nullptr,nullptr,50,60,12,16,0,0,true},
    {"hero",hero_s,nullptr,nullptr,nullptr,0,0,8,8,1,0,true},
    {"eye",nullptr,nullptr,nullptr,&look2,0,0,0,0,0,0,true}};
  const Level levels[] = {{"one",one,4,3,32,24},{"two",two,3,2,400,300}};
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
  assert(!w.go(static_cast<const Spot *>(nullptr)) && w.go(&far,5));
  assert(w.pending==1 && w.nextCarry==5);
  assert(w.load(w.pending,w.nextCarry,w.nextArrival) && w.carry==5);
  assert(w.actors[1].x==52 && w.actors[1].y==68);   // its feet in the middle of the door
  assert(w.camera_x==0 && w.camera_y==40);
  assert(w.restart() && w.load(w.pending,w.nextCarry,w.nextArrival) && w.actors[1].x==52);
  w.actors[1].x = 390; w.follow();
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
  const Definition defs[] = {{"hero",nullptr,nullptr,nullptr,&p,0,0,0,0,0,0,true}};
  const Level levels[] = {{"one",defs,1,-1,0,0}};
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
  static const Behaviour menu{nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,[](World &, Actor &){ ++presses; }};
  static const Script menu_s[] = {{&menu,nullptr,0}};
  static const Text score{"Score {}!",nullptr,0,7,ARC_ALIGN_CENTER,0}, word{"Go",nullptr,0,7,ARC_ALIGN_LEFT,-1};
  static const Button first{-1,true}, second{0,false};
  Parts a, b, c;
  a.text = &score; b.text = c.text = &word; b.button = &second; c.button = &first;
  const Definition defs[] = {
    {"score",nullptr,nullptr,nullptr,&a,0,2,0,0,0,OnScreen+1,true},
    {"lower",menu_s,nullptr,nullptr,&b,0,20,40,12,1,OnScreen+4,true},
    {"upper",menu_s,nullptr,nullptr,&c,0,0,40,12,1,OnScreen+4,true}};
  const Level levels[] = {{"menu",defs,3,-1,0,0}};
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
  assert(w.setText(w.actors[0],"Lost") && w.setText(w.actors[0],"Won {}"));
  w.actors[1].enable(Text_|Button_, false); w.actors[2].enable(Text_, false);
  w.frame(33,0,false); assert(!strcmp(written,"Won -120") && !strcmp(score.text,"Score {}!") && w.focus==2);
  w.unload();
}

static void movement() {
  static const Behaviour hero{};
  static const Script hero_s[] = {{&hero,nullptr,0}};
  // Row 1 stops only from above, row 3 is the ground with a hole at its end.
  static const uint8_t map[] = {255,255,255,255,255,255, 255,1,255,255,255,255, 255,255,255,255,255,255, 0,0,0,0,0,255};
  static const uint8_t solid[32] = {1}, through[32] = {2};
  static const Tiles ground{&sprite,&sprite,{6,4,8,8,map},solid,through};
  static const Body walks{60,0,600,240,0,true,true,true}, ball{0,0,1000,0,50,false,false,false};
  static const Path lift{0,-20,1000,500,Way::Back}, once{30,0,300,0,Way::Once};
  Parts layer, walker, bouncer, platform, sled;
  layer.tiles = &ground; walker.body = &walks; bouncer.body = &ball;
  platform.path = &lift; platform.solid = true;
  sled.path = &once; sled.through = true;
  const Definition defs[] = {
    {"ground",nullptr,nullptr,nullptr,&layer,0,0,0,0,0,0,true},
    {"walker",nullptr,nullptr,nullptr,&walker,20,16,8,8,0,0,true},
    {"ball",nullptr,nullptr,nullptr,&bouncer,8,0,4,4,0,0,true}};
  const Definition lifts[] = {
    {"lift",nullptr,nullptr,nullptr,&platform,0,40,16,4,0,0,true},
    {"rider",hero_s,nullptr,nullptr,nullptr,4,32,8,8,1,0,true},
    {"sled",nullptr,nullptr,nullptr,&sled,100,40,16,4,0,0,true},
    {"other",hero_s,nullptr,nullptr,nullptr,104,32,8,8,1,0,true}};
  const Level levels[] = {{"one",defs,3,-1,48,32},{"two",lifts,4,-1,0,0}};
  World w{levels,2,0};
  assert(w.load(0,0));
  Actor &a = w.actors[1], &b = w.actors[2];
  assert(a.vx==60);
  int far = 0, lowest = 0, highest = 0;
  for (int i=0; i<200; ++i) {
    w.frame(33,0,false);
    if (a.x > far) far = a.x;
    if (b.y > lowest) lowest = b.y;
    if (i > 20 && b.vy < highest) highest = b.vy;
    assert(a.y==16 && a.flip==(a.vx<0) && (a.vx==60 || a.vx==-60));
  }
  assert(far==31 || far==32);                          // turned where the ground ends
  assert(a.x>=0 && b.y==4 && lowest==4 && b.vy==0);  // the ball lies on the row that stops from above
  assert(w.grounded(b));
  b.drop = true;
  for (int i=0; i<60; ++i) w.frame(33,0,false);
  assert(b.y==20);
  b.drop = false;
  assert(w.move(b,0,-18)==0 && b.y==2);               // up through it
  assert(w.load(1,0));
  Actor &up = w.actors[0], &rider = w.actors[1];
  int top = 100;
  for (int i=0; i<40; ++i) { w.frame(25,0,false); if (up.y<top) top = up.y; assert(rider.y+8==up.y); }
  assert(top==20 && w.actors[2].x==130 && w.actors[3].x==134);
  for (int i=0; i<80; ++i) w.frame(25,0,false);
  assert(up.y==40 && rider.y==32);
  rider.y = 60; rider.x = 4; up.y = 53;               // in its way
  w.unload();
  assert(World::distance(Actor{}, Actor{})==0);
  int x, y;
  World::along(Path{100,-50,1000,0,Way::Loop}, 1500, x, y); assert(x==50 && y==-25);
  World::along(Path{100,-50,1000,500,Way::Back}, 1200, x, y); assert(x==100 && y==-50);
  World::along(Path{100,-50,1000,500,Way::Back}, 2000, x, y); assert(x==50 && y==-25);
}

static uint8_t disk[512];
static int32_t onDisk = -1;
static unsigned writes, rang, heardBegin, heardStay, heardEnd;
static char called[32];
static void events() {
  static const Value names[] = {{"coins",3,true},{"lives",2,false}};
  static int numbers[2];
  static const Behaviour alarm{[](World &, Actor &a){ a.timer = 50; },nullptr,
    [](World &, Actor &, Actor &){ ++heardBegin; }, [](World &, Actor &, Actor &){ ++heardStay; }, [](World &, Actor &, Actor &){ ++heardEnd; },
    nullptr,nullptr,nullptr,[](World &, Actor &a){ ++rang; if (rang<3) a.timer = 50; },
    [](World &, Actor &, const char *name){ strcpy(called, name); }};
  static const Behaviour idle{};
  static const Field speed[] = {{"speed",5,Kind::Int},{"on",1,Kind::Bool}}, fast[] = {{"speed",9,Kind::Int}};
  static const Script player_s[] = {{&idle,speed,2},{&alarm,fast,1}};
  static const Body flies{500,0,0,0,0,false,false,true};
  static const Text label{"{coins}/{lives} {x}",nullptr,0,7,0,-1};
  const Act taken[] = {{Do::Add,Who::Self,-1,2,0,0,nullptr},{Do::Remove,Who::Self,-1,0,0,0,nullptr},{Do::Call,Who::Other,-1,0,0,0,"got"}};
  const Act open[] = {{Do::Disable,Who::Object,3,Box_|Look_,0,0,nullptr},{Do::Hide,Who::Self,-1,0,0,0,nullptr},{Do::Set,Who::Self,-1,9,1,0,nullptr}};
  const Act gone[] = {{Do::Remove,Who::Self,-1,0,0,0,nullptr}};
  const Act wake[] = {{Do::Wake,Who::Object,6,0,0,0,nullptr}}, sleep[] = {{Do::Sleep,Who::Object,6,0,0,0,nullptr}};
  const Event ring{On::Touch,3,Test::Least,-1,0,50,0,"hero",taken}, rich{On::Number,3,Test::Least,0,5,50,0,nullptr,open};
  const Event brief{On::After,1,Test::Least,-1,0,100,0,nullptr,gone};
  const Event keys[] = {{On::Button,1,Test::Least,-1,0,50,ARC_BTN_B,nullptr,sleep},{On::Button,1,Test::Least,1,9,50,ARC_BTN_A,nullptr,wake}};
  const Event leaves[] = {{On::Outside,1,Test::Least,-1,0,50,0,nullptr,gone},{On::Wall,1,Test::Least,-1,0,50,0,nullptr,gone}};
  Parts coin, player, gate, hint, bullet, gun, foe, passing, control;
  bullet.body = &flies; bullet.events = leaves; bullet.event_count = 2;
  const Definition shot{"shot",nullptr,nullptr,nullptr,&bullet,0,0,4,4,0,0,true};
  const Act shoot[] = {{Do::Spawn,Who::Self,-1,0,10,2,&shot}};
  const Event guns{On::Every,1,Test::Least,-1,0,100,0,nullptr,shoot};
  coin.events = &ring; coin.event_count = 1; player.tag = "hero"; foe.tag = "foe"; gate.solid = true;
  hint.events = &rich; hint.event_count = 1; hint.text = &label;
  passing.events = &brief; passing.event_count = 1; gun.events = &guns; gun.event_count = 1;
  control.events = keys; control.event_count = 2;
  const Definition defs[] = {
    {"player",player_s,nullptr,nullptr,&player,0,0,8,8,2,0,true},
    {"coin",nullptr,nullptr,nullptr,&coin,20,0,8,8,0,0,true},
    {"foe",nullptr,nullptr,nullptr,&foe,22,0,8,8,0,0,true},
    {"gate",nullptr,nullptr,nullptr,&gate,40,0,8,8,0,0,true},
    {"hint",nullptr,nullptr,nullptr,&hint,0,40,0,0,0,0,true},
    {"passing",nullptr,nullptr,nullptr,&passing,0,50,0,0,0,0,true},
    {"thing",nullptr,nullptr,nullptr,nullptr,300,0,8,8,0,0,true},
    {"control",nullptr,nullptr,nullptr,&control,0,0,0,0,0,0,true}};
  const Definition arms[] = {{"gun",nullptr,nullptr,nullptr,&gun,60,10,8,8,0,0,true,0,0,true}};
  const Level levels[] = {{"one",defs,8,-1,0,0},{"two",arms,1,-1,0,0}};
  api.saves.read = [](const char *name, uint32_t, void *to, uint32_t size) -> int32_t {
    assert(!strcmp(name,"values"));
    if (onDisk > 0) memcpy(to, disk, unsigned(onDisk) < size ? onDisk : size);
    return onDisk;
  };
  api.saves.begin = [](const char *, uint32_t) -> int32_t { onDisk = 0; return 0; };
  api.saves.append = [](const void *from, uint32_t size) -> int32_t { memcpy(disk + onDisk, from, size); onDisk += size; return 0; };
  api.saves.finish = [](int ok) -> int32_t { assert(ok); ++writes; return 0; };
  World w{levels,2,4};
  w.begin(names, numbers, 2);
  assert(w.load(0,0) && w.value("coins")==3 && w.value("none")==0 && !writes);
  Actor &hero = w.actors[0], &coins = w.actors[1], &door = w.actors[3], &thing = w.actors[6];
  assert(w.blocked(hero, 38, 0) && w.next("foe")==w.actors+2 && !w.next("foe",w.actors+2));
  w.frame(60,0,false);
  assert(coins.alive() && rang==1 && !strcmp(written,"3/2 {x}"));  // the foe is not a hero
  hero.x = 13;
  w.frame(60,0,false);
  assert(!coins.def && w.value("coins")==5 && !strcmp(called,"got") && !w.actors[5].alive());
  assert(heardBegin==1 && heardStay==1);               // both hear of it, though the coin is gone
  assert(!w.blocked(hero, 38, 0) && !w.actors[4].visible && w.value("lives")==9 && door.alive());
  w.value("lives") = 8;
  hero.x = 20;                                         // on the foe for two frames
  w.frame(60,0,false); w.frame(60,0,false);
  assert(heardBegin==2 && heardStay==3 && heardEnd==0);
  hero.x = 60;
  w.frame(60,0,false);
  assert(heardEnd==1 && heardStay==3 && w.value("lives")==8);  // a number counts once it changes
  for (int i=0; i<4; ++i) w.frame(60,0,false);
  assert(rang==3 && hero.timer==0);
  w.frame(10,ARC_BTN_B,false); assert(!thing.alive());
  w.frame(10,ARC_BTN_A,false); assert(!thing.alive());         // only with nine lives
  w.value("lives") = 9; w.frame(10,ARC_BTN_A,false); assert(thing.alive());

  // The first script's field wins outside of hooks; a value is the object's own.
  assert(hero.integer("speed")==5 && hero.is(alarm) && hero.is(idle) && hero.boolean("on"));
  assert(hero.set("speed",7) && hero.integer("speed")==7 && hero.set("on",4) && hero.boolean("on") && !hero.set("none",1));
  hero.running = 1; assert(hero.integer("speed")==9); hero.running = 0;
  hero.enable(alarm, false); called[0] = 0; w.send(hero,"x"); assert(!called[0]);
  hero.enable(alarm); w.send(hero,"x"); assert(called[0]=='x');

  assert(w.load(1,0) && writes==1 && onDisk==8);
  Actor &gunner = w.actors[0];
  assert(gunner.flip);
  w.frame(100,0,false);
  w.frame(10,0,false);
  assert(w.actors[1].def==&shot && w.actors[1].vx==-500 && w.actors[1].flip && w.actors[1].x==60+8-10-4-5);
  // A changed Body is this object's own.
  Body *own = w.actors[1].get<Body>();
  assert(own && own==w.actors[1].get<Body>() && !w.actors[1].get<Path>() && !gunner.get<Text>());
  own->gravity = 100;
  assert(flies.gravity==0 && w.actors[1].parts!=&bullet);
  for (int i=0; i<60; ++i) w.frame(33,0,false);
  unsigned shots = 0;
  for (int i=1; i<5; ++i) shots += w.actors[i].def != nullptr;
  assert(shots>=2 && shots<=4);                        // they leave the scene behind the screen
  w.save();
  assert(writes==1);                                   // nothing new
  w.value("coins") = 8; w.unload(); w.save();
  assert(writes==2);
  World next{levels,2,0};
  next.begin(names, numbers, 2);
  assert(next.value("coins")==8 && next.value("lives")==2);
  next.reset();
  assert(next.value("coins")==3);
}

static void alive() {
  static const uint8_t map[] = {0,1,255,2}, solid[32] = {2};
  static const Moving water[] = {{0,2,100}};
  static const Tiles ground{&sprite,&sprite,{2,2,8,8,map},solid,nullptr,water,1,true};
  static const Camera eye{1,100,20,0}, still{-1,0,0,0};
  Parts layer, look, other; layer.tiles = &ground; look.camera = &eye; other.camera = &still;
  const Definition defs[] = {{"ground",nullptr,nullptr,nullptr,&layer,0,0,0,0,0,0,true},
                             {"hero",nullptr,nullptr,nullptr,nullptr,100,100,8,8,0,0,true},
                             {"eye",nullptr,nullptr,nullptr,&look,0,0,0,0,0,0,true},
                             {"still",nullptr,nullptr,nullptr,&other,500,500,0,0,0,0,true}};
  Level level{"one",defs,4,2,1000,1000};
  World w{&level,1,0};
  static uint8_t seen;
  api.gfx.tilemap = [](int32_t,const ArcTilemap *m,int,int){ seen = m->map[0]; };
  assert(w.load(0,0));
  Actor &g = w.actors[0], &hero = w.actors[1];
  assert(w.camera_x==104-64 && w.camera_y==104-32);
  w.frame(60,0,false); assert(seen==0);
  w.frame(60,0,false); assert(seen==1 && w.tile(g,1,1)==0);
  w.frame(100,0,false); assert(seen==0);
  assert(w.tile(g,1,9)==-1 && w.tile(g,9,9)==2 && w.tile(g,-1,0)==-1 && w.tile(hero,0,0)==-1);
  Actor probe{}; probe.width = probe.height = 4;
  assert(w.blocked(probe,9,0) && w.setTile(g,9,0,-1) && !w.blocked(probe,9,0) && !w.setTile(g,99,0,1));
  hero.x += 10; w.follow(); assert(w.camera_x==40);      // inside the free zone
  hero.x += 100; w.follow();
  assert(w.camera_x>40 && w.camera_x<140);
  for (int i=0; i<200; ++i) w.follow();
  assert(w.camera_x==140);
  w.shake(3,200);
  bool shook = false;
  for (int i=0; i<2; ++i) { w.follow(); shook |= w.camera_x!=140; assert(w.camera_x>=137 && w.camera_x<=143); }
  assert(shook);
  w.follow(); assert(w.camera_x==140);
  assert(w.look(w.actors[3]) && w.camera_x==500-64 && w.camera_y==500-32 && !w.look(hero));  // it stands at its place
  w.awake2d = false; hero.vx = 0;
  assert(!w.runs(hero) && w.runs(w.actors[3]));
  w.unload();
}

int main() {
  arc_sys = &api.sys;
  api.memory.alloc = [](size_t bytes,int) -> void * {
    assert(allocs < 40);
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
  const Behaviour hooks{create,update,contact,nullptr,nullptr,nullptr,ended};
  const Field params[] = {{"target",1,Kind::Object},{"dx",1,Kind::Int},{"on",1,Kind::Bool}};
  const Script hooks_s[] = {{&hooks,params,3}};
  const Definition defs[] = {{"hero",hooks_s,&sprite,&sprite,nullptr,0,0,0,0,1,0,true},
                             {"goal",nullptr,&sprite,&sprite,nullptr,2,0,0,0,0,0,true}};
  const Level levels[] = {{"level",defs,2,-1,0,0},{"menu",nullptr,0,-1,0,0}};
  World w{levels,2,1};
  assert(w.load(0,0) && creates==1);
  w.frame(33,0,true);
  assert(updates==1 && contacts==1 && !w.actors[2].alive());
  w.frame(33,0,true);
  assert(w.go("menu"));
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
  const Behaviour ghost{nullptr,[](World &, Actor &){ ++ticks; },nullptr,nullptr,nullptr,[](World &, Actor &){ ++drawn; }};
  const Script ghost_s[] = {{&ghost,nullptr,0}};
  const Definition one[] = {{"ghost",ghost_s,&sprite,&sprite,nullptr,0,0,0,0,1,0,false}};
  const Level dark[] = {{"dark",one,1,-1,0,0}};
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
  movement();
  events();
  alive();
  assert(!allocs);
}

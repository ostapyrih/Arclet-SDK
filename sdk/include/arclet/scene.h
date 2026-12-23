// Scenes made in Arclet Studio: objects from generated tables, scripts, tile
// layers, animation, sounds and screens. See sdk/docs/en/scenes.md.
#pragma once
#include <arclet/arclet.h>
#include <string.h>

namespace arc::scene {
struct World;
struct Actor;
struct Definition;
struct Space;    // 3D, <arclet/scene3d.h>
struct Depth;
struct Space3;
using Hook = void (*)(World &, Actor &);
using Meeting = void (*)(World &, Actor &, Actor &other);
struct Behaviour {
  Hook create = nullptr;
  Hook update = nullptr;
  Meeting touch = nullptr;  // another object begins to touch this one
  Meeting stay = nullptr;   // each frame while they touch, the first one too
  Meeting leave = nullptr;  // they do not touch any more
  Hook draw = nullptr;
  Hook destroy = nullptr;
  Hook press = nullptr;     // A on the focused Button of this object
  Hook timer = nullptr;     // actor.timer has run out
  void (*event)(World &, Actor &, const char *name) = nullptr;  // `call` of an Event, or world.send
};

// ---- What the author sets. The scene compiler writes these tables.

enum class Kind : uint8_t { Int, Bool, Object, Sprite, Sound, Music, Scene, Prefab, Spot };
// An object of any scene, to arrive at.
struct Spot { const char *scene, *object; };
struct Field { const char *name; int32_t value; Kind kind; const void *data = nullptr, *mono = nullptr; };
struct Script { const Behaviour *does; const Field *fields; uint16_t count; };
// Tile numbers from `tile` on, one after another in its place.
struct Moving { uint8_t tile, count; uint16_t ms; };
// A layer of tiles. solid and through have one bit per tile number.
struct Tiles {
  const ArcSprite *color, *mono;
  ArcTilemap map;
  const uint8_t *solid;
  const uint8_t *through = nullptr;  // stops only what falls on it
  const Moving *moving = nullptr;
  uint8_t moving_count = 0;
  bool changes = false;              // setTile works
};
enum class When : uint8_t { Never, Still, Moving, Rising, Falling };
struct Clip {
  const char *name;
  const ArcSprite *color, *mono;
  const uint16_t *frames;
  uint16_t count, ms;
  bool loop;
  When when;      // the first clip whose condition holds is shown
  int16_t next;   // the clip after one that does not loop, or -1
  const ArcSample *sound;  // played when the clip starts
};
// "{}" in the text shows the state of the object in `value`.
struct Text {
  const char *text;
  const ArcStrings *strings;
  uint16_t key;
  uint8_t color, align;
  int16_t value;
};
struct Button { int16_t target; bool first; };
// How an object is placed among the others and against the camera.
struct Layer {
  int16_t order;         // higher is drawn later; objects of one order as in the list
  uint8_t move_x, move_y;  // percent of the camera's way: 100 with the world, 0 not at all
  bool repeat_x, repeat_y;  // side by side over the whole screen
};
enum class Form : uint8_t { Rect, Circle, Line, Rise };  // Rise: a line from the bottom left
struct Shape { Form form; bool fill; uint8_t color, mono; uint16_t width, height; };  // colours on Color and Mono
// Dots that fly out of the middle of the object's Box, or of its position.
struct Burst {
  bool always;                 // `count` in a second, else `count` at once when asked
  uint8_t count, size, color;
  uint16_t life, speed;        // ms, pixels in a second
  uint16_t direction, spread;  // degrees: 0 right, 90 up
  int16_t gravity;             // pixels in a second, every second
};
// Speed in pixels a second.
struct Body {
  int16_t speed_x, speed_y, gravity;
  uint16_t fall;   // the fastest it falls; 0 = no limit
  uint8_t bounce;  // percent of the speed it leaves the ground with
  bool turn;       // goes back from a wall
  bool ledges;     // and from the end of the ground
  bool face;       // the sprite looks where it goes
};
enum class Way : uint8_t { Back, Loop, Once };
// Goes x, y away from its place in `time` ms, and carries what stands on it.
struct Path { int16_t x, y; uint16_t time, wait; Way way; };
// A number of the whole game: world.value("coins").
struct Value { const char *name; int32_t start; bool save; };
enum class Test : uint8_t { Least, Less, Equal };
// When an Event happens. Outside, Wall and Number: once each time it becomes true.
enum class On : uint8_t { Start, Touch, Leave, Press, Remove, Button, Every, After, Number, Outside, Wall };
enum class Do : uint8_t { Spawn, Remove, Show, Hide, Wake, Sleep, Enable, Disable, Add, Set, Sound, Music, StopSound, StopMusic,
                          Burst, Camera, Call };
enum class Who : uint8_t { Self, Other, Object };
struct Act {
  Do what;
  Who who;
  int16_t object;    // of Who::Object
  int32_t amount;    // of Add and Set; a volume; the components of Enable and Disable
  int16_t x, y;      // where to spawn; the number; pan and repeat of a sound
  const void *data;  // prefab, sound, song or name
};
// What happens to the object -> what to do, one act after another.
struct Event {
  On when;
  uint8_t count;
  Test test;
  int16_t value;       // only while this number passes the test; -1 = always
  int32_t amount;
  uint16_t time, button;
  const char *tag;     // Touch, Leave: only with an object that has it
  const Act *acts;
};
// What the player sees of the flat world. Without an object to follow it stands at its own place.
struct Camera { int16_t follow; uint16_t smooth, free_x, free_y; };
// Components that can be off: actor.enable(Body_, false). Several can be joined with |.
enum Component : uint32_t {
  Look_ = 1, Box_ = 2, Body_ = 4, Path_ = 8, Spin_ = 16, Text_ = 32, Button_ = 64, Particles_ = 128, Events_ = 256,
  Scripts_ = 0xFF0000u,
};
struct Parts {
  const Tiles *tiles = nullptr;
  const Clip *clips = nullptr;
  const Text *text = nullptr;
  const Button *button = nullptr;
  const Layer *layer = nullptr;
  const Shape *shape = nullptr;
  const Burst *bursts = nullptr;
  const Body *body = nullptr;
  const Path *path = nullptr;
  const Event *events = nullptr;
  const Camera *camera = nullptr;
  const Space *space = nullptr;  // the object is in 3D
  const char *tag = nullptr, *touches = nullptr;  // touches: notices only objects with this tag
  uint8_t clip_count = 0, burst_count = 0, event_count = 0;
  bool solid = false;
  bool through = false;  // stops only what falls on it
};
enum : uint8_t { InWorld = 0, OnScreen = 1 };  // then 9 anchors, left to right, top to bottom
struct Definition {
  const char *id;
  const Script *scripts;
  const ArcSprite *color, *mono;
  const Parts *parts;
  int16_t x, y;
  uint16_t width, height;
  uint8_t count;       // of scripts
  uint8_t anchor;
  bool visible;
  uint32_t off = 0;    // components that are off at the start
  uint16_t frame = 0;  // of the sprite
  bool flip = false;
};
struct Level {
  const char *id;
  const Definition *objects;
  uint16_t count;
  int16_t camera;          // the object with the camera at the start, or -1
  uint16_t width, height;  // of the tile layers; 0 without them
  uint8_t background = 0, background_mono = 0;
  bool particles = false;
  // The scene opens and closes with this; ms 0 = at once.
  uint16_t fade = 0;
  uint8_t fade_color = 0;
  bool blinds = false;     // strips over the whole screen instead of a curtain
  const Depth *depth = nullptr;  // the 3D of the scene
};

// ---- The running scene

enum Side : uint8_t { HitLeft = 1, HitRight = 2, HitTop = 4, HitBottom = 8, HitFront = 16, HitBack = 32 };

// Where an object in 3D is: X to the right, Y up, Z forward, and degrees.
struct Place {
  int32_t x, y, z;
  int16_t yaw, pitch, roll;
  int16_t part[3];  // of the turns of its Spin
};

template <class T> struct Held;
template <> struct Held<Text> { static constexpr auto at = &Parts::text; };
template <> struct Held<Button> { static constexpr auto at = &Parts::button; };
template <> struct Held<Layer> { static constexpr auto at = &Parts::layer; };
template <> struct Held<Shape> { static constexpr auto at = &Parts::shape; };
template <> struct Held<Body> { static constexpr auto at = &Parts::body; };
template <> struct Held<Path> { static constexpr auto at = &Parts::path; };
template <> struct Held<Camera> { static constexpr auto at = &Parts::camera; };
template <> struct Held<Space> { static constexpr auto at = &Parts::space; };

struct Actor {
  const Definition *def;
  const Parts *parts;      // its components; get<Body>() to change one
  int32_t x, y;
  uint16_t width, height;  // nonzero dimensions enable contact
  int32_t state, image;
  bool active, removed, created;
  bool visible;            // false: neither the sprite nor the draw hook runs
  bool flip;               // draw the sprite mirrored
  uint16_t frame;          // the picture of the sprite, without animation
  bool held;               // the current clip was chosen by a script
  int8_t clip;             // -1 without animation
  uint16_t step, clock;    // position in the clip, ms in this frame
  int32_t last_x, last_y;
  int32_t vx, vy;          // speed of its Body, pixels in a second
  int32_t timer;           // ms until the timer hook; 0 = off
  bool drop;               // falls through what stops only from above
  uint8_t hit;             // the sides its Body or Path hit in this frame
  // The rest belongs to the scene.
  bool away, ghost;        // setActive(a, false); does not stop others now
  uint8_t running;         // the script whose hook runs
  uint16_t seen;           // events whose condition was true already
  uint32_t off;            // components that are off
  int32_t *own;            // values of fields that a script has set
  const ArcSprite *skin;   // another sprite, by setSprite
  char *words;             // another text, by setText
  int32_t part_x, part_y, pull;
  uint32_t age, way;
  uint8_t *cells, *art;    // a layer that changes: its tiles, and what is drawn
  Place *place;            // of an object in 3D, else null; x and y are not used then

  // Finds a field of the script that runs, then of the others.
  const Field *field(const char *name, Kind kind, unsigned *place = nullptr) const {
    const Field *found = nullptr;
    unsigned at = 0;
    for (unsigned i=0; i<def->count; ++i) {
      const Script &s = def->scripts[i];
      for (unsigned j=0; j<s.count; ++j, ++at) {
        if (s.fields[j].kind != kind || strcmp(name, s.fields[j].name) || (found && i != running)) continue;
        found = s.fields + j;
        if (place) *place = at;
      }
    }
    return found;
  }
  int32_t number(const char *name, Kind kind) const {
    unsigned at = 0;
    auto f = field(name, kind, &at);
    return !f ? 0 : own ? own[at] : f->value;
  }
  // The values the author set for this object, by the names of the script's fields.
  int32_t integer(const char *name) const { return number(name, Kind::Int); }
  bool boolean(const char *name) const { return number(name, Kind::Bool); }
  // Another value of a number or a switch, for this object alone.
  bool set(const char *name, int32_t value) {
    unsigned at = 0, all = 0;
    auto f = field(name, Kind::Int, &at);
    const bool whole = f;
    if (!f) f = field(name, Kind::Bool, &at);
    if (!f) return false;
    if (!own) {
      for (unsigned i=0; i<def->count; ++i) all += def->scripts[i].count;
      own = static_cast<int32_t *>(arc::sys().memory->alloc(sizeof(int32_t) * all, 0));
      if (!own) return false;
      for (unsigned i=0, n=0; i<def->count; ++i)
        for (unsigned j=0; j<def->scripts[i].count; ++j) own[n++] = def->scripts[i].fields[j].value;
    }
    own[at] = whole ? value : value != 0;
    return true;
  }
  // Null when the author left the field empty.
  const ArcSprite *sprite(const char *name) const {
    auto f = field(name, Kind::Sprite);
    return f ? static_cast<const ArcSprite *>(arc::monoPanel() ? f->mono : f->data) : nullptr;
  }
  const ArcSample *sound(const char *name) const {
    auto f = field(name, Kind::Sound);
    return f ? static_cast<const ArcSample *>(f->data) : nullptr;
  }
  const ArcSong *music(const char *name) const {
    auto f = field(name, Kind::Music);
    return f ? static_cast<const ArcSong *>(f->data) : nullptr;
  }
  const char *scene(const char *name) const {
    auto f = field(name, Kind::Scene);
    return f ? static_cast<const char *>(f->data) : nullptr;
  }
  // An object of any scene: world.go(actor.spot("exit")).
  const Spot *spot(const char *name) const {
    auto f = field(name, Kind::Spot);
    return f ? static_cast<const Spot *>(f->data) : nullptr;
  }
  // An object that world.spawn(...) can make.
  const Definition *prefab(const char *name) const {
    auto f = field(name, Kind::Prefab);
    return f ? static_cast<const Definition *>(f->data) : nullptr;
  }
  // A component of this object to change, or null without it: actor.get<Body>()->gravity = 0.
  // Body, Path, Shape, Layer, Text, Button, Camera, and Space in 3D. Other objects keep theirs.
  template <class T> T *get() {
    constexpr auto at = Held<T>::at;
    if (!parts || !(parts->*at)) return nullptr;
    const auto copy = [](const void *from, size_t size) {
      void *p = arc::sys().memory->alloc(size, 0);
      if (p) memcpy(p, from, size);
      return p;
    };
    if (parts == def->parts) {
      auto *mine = static_cast<const Parts *>(copy(parts, sizeof(Parts)));
      if (!mine) return nullptr;
      parts = mine;
    }
    if (parts->*at == def->parts->*at) {
      auto *mine = static_cast<const T *>(copy(parts->*at, sizeof(T)));
      if (!mine) return nullptr;
      const_cast<Parts *>(parts)->*at = mine;
    }
    return const_cast<T *>(parts->*at);
  }
  // Turns components off and on: actor.enable(Body_, false).
  void enable(uint32_t components, bool on = true) { off = on ? off & ~components : off | components; }
  bool enabled(uint32_t component) const { return !(off & component); }
  // The same for one script: actor.enable(game_scripts::Walk, false).
  void enable(const Behaviour &script, bool on = true) {
    for (unsigned i=0; i<def->count; ++i) if (def->scripts[i].does == &script) enable(1u << (16 + i), on);
  }
  // False once it is removed, and while it is not active.
  bool alive() const { return def && active && !removed && !away; }
  bool onScreen() const { return def->anchor != InWorld; }
  // Whether the object has this script: other.is(game_scripts::Coin).
  bool is(const Behaviour &script) const {
    for (unsigned i=0; def && i<def->count; ++i) if (def->scripts[i].does == &script) return true;
    return false;
  }
  // The tag of its Box.
  bool tagged(const char *tag) const {
    return def && parts && parts->tag && !strcmp(parts->tag, tag);
  }
};

// Plays a sound of the author's choice; nothing when the field is empty.
// `repeat` lasts until stop() or the end of the scene.
struct Voices {
  // Channel 0 belongs to notes and music; sounds take turns on the others.
  static constexpr int kCount = ARC_SND_CHANNELS - 1;
  const ArcSample *sound[kCount] = {};
  ArcSample repeated[kCount] = {};  // the mixer reads it while it plays
  bool repeats[kCount] = {};
  uint8_t next = 0;
  const ArcSong *song = nullptr;
};
inline Voices &voices() { static Voices v; return v; }
inline void play(const ArcSample *s, uint32_t volume = 12, int32_t pan = 0, bool repeat = false) {
  if (!s) return;
  ARCLET_MARK_USE(audio);
  Voices &v = voices();
  int at = v.next;
  // A sound that repeats keeps its channel while another one is left.
  for (int i = 0; i < v.kCount && v.repeats[at]; ++i) at = (at + 1) % v.kCount;
  v.next = uint8_t((at + 1) % v.kCount);
  v.sound[at] = s;
  v.repeats[at] = repeat;
  const auto &audio = *arc::sys().audio;
  if (repeat) {
    audio.stop(1 + at);
    v.repeated[at] = *s;
    v.repeated[at].loop = 1;
  }
  audio.pan(1 + at, pan);
  audio.sample(1 + at, repeat ? &v.repeated[at] : s, volume);
}
inline void stop(const ArcSample *s) {
  Voices &v = voices();
  for (int i = 0; s && i < v.kCount; ++i) {
    if (v.sound[i] != s) continue;
    arc::sys().audio->stop(1 + i);
    v.sound[i] = nullptr;
    v.repeats[i] = false;
  }
}
// A song that plays already goes on, so the next scene can ask for the same music.
inline void play(const ArcSong *s, uint32_t volume = 15, int32_t pan = 0) {
  if (!s) return;
  arc::musicMix(volume, pan);
  if (voices().song == s && arc::sys().audio->music_playing()) return;
  voices().song = s;
  arc::music(*s);
}
inline void stop(const ArcSong *s) {
  if (!s || voices().song != s) return;
  arc::sys().audio->music_stop();
  voices().song = nullptr;
}

// What draws and moves the objects in 3D. A game without them does not have it.
struct Engine3 {
  bool (*load)(World &);
  void (*unload)(World &);
  void (*enter)(World &, Actor &);  // a new object: puts it in its place
  void (*step)(World &);
  void (*draw)(World &);
  bool (*camera)(const Actor &);     // it has a Camera3D
  void (*aim)(World &);              // puts the view at the active camera at once
};

struct World {
  const Level *levels;
  uint16_t count, spare;
  const Level *level = nullptr;
  Actor *actors = nullptr;
  unsigned capacity = 0;
  int32_t carry = 0;
  uint32_t elapsed = 0;
  int pending = -1;
  int32_t nextCarry = 0;
  const char *arrival = nullptr, *nextArrival = nullptr;  // the object to arrive at
  bool leaving = false, mono = false;
  int camera_x = 0, camera_y = 0;
  int focus = -1;  // the slot of the focused Button
  int camera = -1;    // the slot of the active camera
  bool deep = false;  // it is a Camera3D: the models are drawn, not the flat world
  bool awake2d = true, awake3d = true;  // false: that part of the scene stands still

  struct Particle {
    int32_t x, y, vx, vy;  // 1/256 pixel, and that in a second
    int16_t gravity, order;
    uint16_t left;         // ms to live; 0 = free
    uint8_t size, color;
    bool fixed;            // on the screen rather than in the world
  };
  static constexpr unsigned kParticles = 64;
  Particle *particles = nullptr;
  uint32_t clock = 0, dice = 1;     // ms in this scene
  uint16_t opening = 0, closing = 0;  // ms of the fade: left to open, passed to close
  int32_t eye_x = 0, eye_y = 0;       // the point the view looks at
  int view_x = 0, view_y = 0;         // the camera without the shake
  uint16_t shaking = 0;
  uint8_t shake_size = 0;
  const Value *names = nullptr;       // the numbers of the game
  int *numbers = nullptr;
  uint16_t named = 0;
  uint32_t kept = 0;                  // the saved numbers, to write only new ones
  const Engine3 *engine3 = nullptr;
  Space3 *space = nullptr;            // the 3D of this scene

  // ---- Numbers of the game

  // A number that all scenes share: world.value("coins") += 1.
  int &value(const char *name) {
    static int none;
    for (unsigned i=0; i<named; ++i)
      if (!strcmp(names[i].name, name)) return numbers[i];
    return none = 0;
  }
  static uint32_t mix(uint32_t h, const void *data, unsigned size) {
    for (auto p = static_cast<const uint8_t *>(data); size--; ) h = (h ^ *p++) * 16777619u;
    return h;
  }
  static constexpr const char *kFile = "values";
  static constexpr unsigned kSaved = 64;
  struct Saved { uint32_t name; int32_t value; };
  // All numbers at their start; saved ones as they were left.
  void begin(const Value *list, int *room, unsigned size) {
    names = list; numbers = room; named = size;
    reset();
    Saved saved[kSaved];
    int32_t read = arc::sys().saves->read(kFile, 0, saved, sizeof saved);
    for (int i=0; i < read / int(sizeof(Saved)); ++i)
      for (unsigned j=0; j<named; ++j)
        if (names[j].save && mix(2166136261u, names[j].name, strlen(names[j].name)) == saved[i].name) numbers[j] = saved[i].value;
    kept = pack(saved, read);
  }
  // A new game: every number as the author set it.
  void reset() {
    for (unsigned i=0; i<named; ++i) numbers[i] = names[i].start;
  }
  uint32_t pack(Saved *saved, int32_t &size) const {
    unsigned n = 0;
    for (unsigned i=0; i<named && n<kSaved; ++i)
      if (names[i].save) saved[n++] = {mix(2166136261u, names[i].name, strlen(names[i].name)), numbers[i]};
    size = n * sizeof(Saved);
    return mix(2166136261u, saved, size);
  }
  // Keeps the saved numbers now. The scene does it by itself when it changes and when the game ends.
  void save() {
    if (!named) return;
    Saved saved[kSaved];
    int32_t size = 0;
    const uint32_t now = pack(saved, size);
    if (size && now != kept && arc_save_write(arc_sys, kFile, saved, size) == 0) kept = now;
  }
  bool passes(const Event &e) const {
    if (e.value < 0) return true;
    const int32_t v = numbers[e.value];
    return e.test == Test::Least ? v >= e.amount : e.test == Test::Less ? v < e.amount : v == e.amount;
  }

  // References always address the original authored slot, never a later clone.
  Actor *at(int slot) {
    return slot >= 0 && slot < level->count && actors[slot].alive() ? actors + slot : nullptr;
  }
  // The object the author linked in a field, or null when it is empty or removed.
  Actor *reference(const Actor &owner, const char *name) {
    auto f = owner.field(name, Kind::Object);
    return f ? at(f->value) : nullptr;
  }
  // An object of this scene by its ID.
  Actor *find(const char *id) {
    for (unsigned i=0; i<level->count; ++i)
      if (!strcmp(level->objects[i].id, id)) return at(i);
    return nullptr;
  }
  // The next object with a tag: for (Actor *a = nullptr; (a = world.next("enemy", a)); ) ...
  Actor *next(const char *tag, const Actor *after = nullptr) {
    for (unsigned i = after ? unsigned(after - actors) + 1 : 0; i<capacity; ++i)
      if (actors[i].alive() && actors[i].tagged(tag)) return actors + i;
    return nullptr;
  }
  // Takes the object out of the game and brings it back: it is not drawn, does not move,
  // touch or run. Another object must bring it back.
  void setActive(Actor &a, bool on) { a.away = !on; }
  // Calls the event hook of its scripts.
  void send(Actor &a, const char *name) {
    run(a, [&](const Behaviour &b) { if (b.event) b.event(*this, a, name); });
  }
  template <class Call> void run(Actor &a, Call call) {
    const uint8_t before = a.running;
    for (unsigned i=0; i<a.def->count; ++i) {
      if (!a.enabled(1u << (16 + i))) continue;
      a.running = uint8_t(i);
      call(*a.def->scripts[i].does);
    }
    a.running = before;
  }
  void run(Actor &a, Hook Behaviour::*hook) {
    run(a, [&](const Behaviour &b) { if (b.*hook && !a.removed) (b.*hook)(*this, a); });
  }
  // Another sprite for this object; null brings back its own.
  void setSprite(Actor &a, const ArcSprite *sprite) {
    if (a.skin == sprite) return;
    const int32_t image = a.image;
    a.skin = sprite;
    a.image = 0;
    drop(image);
  }
  // Another text for an object with a Text. It is copied. "{coins}" shows a number here too.
  bool setText(Actor &a, const char *words) {
    Text *t = a.get<Text>();
    const size_t size = strlen(words) + 1;
    char *mine = t ? static_cast<char *>(sys().memory->alloc(size, 0)) : nullptr;
    if (!mine) return false;
    memcpy(mine, words, size);
    if (a.words) sys().memory->free(a.words);
    t->text = a.words = mine;
    t->strings = nullptr;
    return true;
  }
  // The player looks through this object's Camera or Camera3D from now on.
  bool look(Actor &a) {
    const bool is3d = space && engine3->camera(a);
    if (!is3d && !(a.parts && a.parts->camera)) return false;
    camera = &a - actors;
    deep = is3d;
    if (is3d) engine3->aim(*this);
    else follow(true);
    return true;
  }
  // Opens another scene after this frame. The number arrives there as carry.
  bool go(const char *id, int32_t transfer = 0) {
    if (!id) return false;
    for (unsigned i=0; i<count; ++i)
      if (!strcmp(levels[i].id, id)) return enter(i, nullptr, transfer);
    return false;
  }
  // The same, to arrive at an object of that scene: see arrive().
  bool go(const char *id, const char *object, int32_t transfer = 0) {
    if (!go(id, transfer)) return false;
    nextArrival = object;
    return true;
  }
  bool go(const Spot *spot, int32_t transfer = 0) { return spot && go(spot->scene, spot->object, transfer); }
  // In a create hook: puts the object where go() said, its feet at the feet of what is there.
  bool arrive(Actor &a) {
    const Actor *to = nullptr;
    for (unsigned i=0; arrival && i<level->count; ++i)
      if (!strcmp(level->objects[i].id, arrival)) to = actors + i;
    if (!to) return false;
    if (a.place && to->place) { *a.place = *to->place; return true; }
    a.x = a.last_x = to->width ? to->x + (int(to->width) - a.width) / 2 : to->x;
    a.y = a.last_y = to->height ? to->y + int(to->height) - a.height : to->y;
    return true;
  }
  // The next scene can be loaded: the old one has closed.
  bool ready() const { return pending >= 0 && (!level || closing >= level->fade); }
  bool enter(unsigned scene, const char *object, int32_t transfer) {
    if (leaving || pending >= 0 || scene >= count) return false;
    pending = scene;
    nextArrival = object;
    nextCarry = transfer;
    closing = 0;
    return true;
  }
  // The same scene from its beginning.
  bool restart() { return level && enter(level - levels, arrival, carry); }

  static Actor fresh(const Definition *d, int32_t x, int32_t y) {
    Actor a{};
    a.def = d; a.parts = d->parts; a.off = d->off; a.x = a.last_x = x; a.y = a.last_y = y;
    a.width = d->width; a.height = d->height;
    a.visible = d->visible;
    a.frame = d->frame;
    a.flip = d->flip;
    a.clip = -1;
    if (d->parts && d->parts->body) { a.vx = d->parts->body->speed_x; a.vy = d->parts->body->speed_y; }
    return a;
  }
  // A new object from a prefab: spawn(actor.prefab("bullet"), x, y). Null without room for it.
  Actor *spawn(const Definition *what, int32_t x, int32_t y) {
    if (leaving || !what || (what->parts && what->parts->space && !space)) return nullptr;
    for (unsigned j=level->count; j<capacity; ++j) {
      if (actors[j].def) continue;
      actors[j] = fresh(what, x, y);
      if (space) engine3->enter(*this, actors[j]);
      return actors+j;
    }
    return nullptr;
  }
  // A copy of an object of this scene, while runtime/spare has room.
  Actor *spawn(const char *id, int32_t x, int32_t y) {
    for (unsigned i=0; i<level->count; ++i)
      if (!strcmp(level->objects[i].id, id)) return spawn(level->objects+i, x, y);
    return nullptr;
  }
  // Takes the object out of the scene after this frame.
  void remove(Actor &a) {
    if (a.removed) return;
    a.removed = true;
    fire(a, On::Remove);
  }

  // ---- Solid tiles and boxes

  static const uint8_t *cellsOf(const Actor &layer) {
    return layer.cells ? layer.cells : layer.parts->tiles->map.map;
  }
  // The place of a point of the level in the tiles of a layer, or -1.
  static int cellAt(const Actor &layer, int x, int y) {
    if (!layer.parts || !layer.parts->tiles) return -1;
    const ArcTilemap &m = layer.parts->tiles->map;
    x -= layer.x; y -= layer.y;
    if (x < 0 || y < 0 || x >= m.cols * m.tile_w || y >= m.rows * m.tile_h) return -1;
    return y / m.tile_h * m.cols + x / m.tile_w;
  }
  // The number of the tile at a point of the level, or -1.
  int tile(const Actor &layer, int x, int y) const {
    const int at = cellAt(layer, x, y);
    const uint8_t n = at < 0 ? ARC_NO_COLOR : cellsOf(layer)[at];
    return n == ARC_NO_COLOR ? -1 : n;
  }
  // Some tile of the layer shows its next picture in this frame.
  bool turns(const Actor &layer) const {
    const Tiles &t = *layer.parts->tiles;
    for (unsigned j=0; j<t.moving_count; ++j)
      if (clock / t.moving[j].ms != (clock - (elapsed < 100 ? elapsed : 100)) / t.moving[j].ms) return true;
    return false;
  }
  // Puts another tile there, -1 for none. Only in a layer whose Tiles may change.
  bool setTile(Actor &layer, int x, int y, int tile) {
    const int at = layer.cells ? cellAt(layer, x, y) : -1;
    if (at < 0) return false;
    layer.cells[at] = tile < 0 ? ARC_NO_COLOR : uint8_t(tile);
    if (layer.art) redraw(layer);
    return true;
  }
  void redraw(Actor &layer) {
    const Tiles &t = *layer.parts->tiles;
    const uint8_t *from = cellsOf(layer);
    for (unsigned i=0; i < unsigned(t.map.cols) * t.map.rows; ++i) {
      layer.art[i] = from[i];
      for (unsigned j=0; j<t.moving_count; ++j)
        if (from[i] == t.moving[j].tile) layer.art[i] = uint8_t(from[i] + clock / t.moving[j].ms % t.moving[j].count);
    }
  }
  bool solidTile(const Actor &layer, int x, int y, int w, int h) const {
    const Tiles &t = *layer.parts->tiles;
    const uint8_t *cells = cellsOf(layer);
    if (!t.solid || !t.map.tile_w || !t.map.tile_h) return false;
    x -= layer.x; y -= layer.y;
    const int tw = t.map.tile_w, th = t.map.tile_h;
    int left = x < 0 ? 0 : x / tw, top = y < 0 ? 0 : y / th;
    if (x + w <= 0 || y + h <= 0) return false;
    int right = (x + w - 1) / tw, bottom = (y + h - 1) / th;
    if (right >= t.map.cols) right = t.map.cols - 1;
    if (bottom >= t.map.rows) bottom = t.map.rows - 1;
    for (int r=top; r<=bottom; ++r)
      for (int c=left; c<=right; ++c) {
        const uint8_t tile = cells[r * t.map.cols + c];
        if (tile != ARC_NO_COLOR && (t.solid[tile >> 3] >> (tile & 7) & 1)) return true;
      }
    return false;
  }
  // Would `a` touch something solid at x, y? The sides of the level are walls,
  // its top and bottom are open.
  bool blocked(const Actor &a, int x, int y) const {
    return (level->width && (x < 0 || x + a.width > level->width)) || solid(a, x, y, a.width, a.height);
  }
  bool solid(const Actor &a, int x, int y, int width, int height) const {
    for (unsigned i=0; i<capacity; ++i) {
      const Actor &b = actors[i];
      if (&b == &a || !stops(b)) continue;
      if (b.parts->tiles && b.enabled(Look_) && solidTile(b, x, y, width, height)) return true;
      if (b.parts->solid && b.enabled(Box_) && x < b.x + b.width && b.x < x + width &&
          y < b.y + b.height && b.y < y + height) return true;
    }
    return false;
  }
  static bool stops(const Actor &b) {
    return b.def && !b.removed && !b.away && !b.ghost && b.parts && !b.onScreen() && !b.place;
  }
  // Would something `width` wide with its lowest row at y come down on a floor
  // that stops only from above?
  bool floor(const Actor &a, int x, int y, int width) const {
    if (a.drop) return false;
    for (unsigned i=0; i<capacity; ++i) {
      const Actor &b = actors[i];
      if (&b == &a || !stops(b)) continue;
      const Parts &p = *b.parts;
      if (p.through && b.enabled(Box_) && y == b.y && x < b.x + b.width && b.x < x + width) return true;
      if (!p.tiles || !p.tiles->through || !b.enabled(Look_)) continue;
      const ArcTilemap &m = p.tiles->map;
      const int row = y - b.y;
      if (row < 0 || row % m.tile_h || row >= m.rows * m.tile_h) continue;
      for (int at = x; ; at += m.tile_w) {
        if (at > x + width - 1) at = x + width - 1;
        const int n = tile(b, at, y);
        if (n >= 0 && (p.tiles->through[n >> 3] >> (n & 7) & 1)) return true;
        if (at == x + width - 1) break;
      }
    }
    return false;
  }
  bool stands(const Actor &a, int x, int width) const {
    return solid(a, x, a.y + 1, width, a.height) || floor(a, x, a.y + a.height, width);
  }
  // Stands on something solid.
  bool grounded(const Actor &a) const { return stands(a, a.x, a.width); }
  // Moves up to the first obstacle, X first. Returns the sides that were hit.
  uint8_t move(Actor &a, int dx, int dy) {
    uint8_t hit = 0;
    for (int s = dx < 0 ? -1 : 1; dx; dx -= s) {
      if (blocked(a, a.x + s, a.y)) { hit |= s < 0 ? HitLeft : HitRight; break; }
      a.x += s;
    }
    for (int s = dy < 0 ? -1 : 1; dy; dy -= s) {
      if (blocked(a, a.x, a.y + s) || (s > 0 && a.height && floor(a, a.x, a.y + a.height, a.width))) { hit |= s < 0 ? HitTop : HitBottom; break; }
      a.y += s;
    }
    return hit;
  }

  // ---- Movement

  void fall(Actor &a, const Body &b) {
    const int ms = elapsed < 50 ? int(elapsed) : 50;
    a.pull += b.gravity * ms;
    a.vy += a.pull / 1000;
    a.pull %= 1000;
    if (b.fall && a.vy > b.fall) a.vy = b.fall;
    a.part_x += a.vx * ms;
    a.part_y += a.vy * ms;
    int dx = a.part_x / 1000;
    const int dy = a.part_y / 1000;
    a.part_x -= dx * 1000;
    a.part_y -= dy * 1000;
    // The end of the ground stops only what stands on it.
    const bool edge = b.ledges && dx && a.width && grounded(a) && !stands(a, dx > 0 ? a.x + a.width - 1 + dx : a.x + dx, 1);
    if (edge) dx = 0;
    a.hit = move(a, dx, dy);
    if (edge || (a.hit & (HitLeft | HitRight))) { a.vx = b.turn ? -a.vx : 0; a.part_x = 0; }
    if (a.hit & (HitTop | HitBottom)) {
      a.vy = -a.vy * b.bounce / 100;
      // Too slow to leave the ground: it lies.
      if (a.vy < 0 && b.gravity > 0 && -a.vy < b.gravity / 20) a.vy = 0;
      a.part_y = 0;
    }
    if (b.face && a.vx) a.flip = a.vx < 0;
  }
  // Where an object with a Path is after `way` ms, away from its place.
  static void along(const Path &p, uint32_t way, int &x, int &y) {
    const uint32_t leg = uint32_t(p.time) + p.wait;
    uint32_t in = way;
    bool back = false;
    if (p.way == Way::Loop) in = way % leg;
    else if (p.way == Way::Back) { in = way % leg; back = way / leg & 1; }
    const int32_t part = in < p.time ? int32_t(in) : p.time;
    x = int64_t(p.x) * (back ? p.time - part : part) / p.time;
    y = int64_t(p.y) * (back ? p.time - part : part) / p.time;
  }
  void follow(Actor &a, const Path &p) {
    int x, y, nx, ny;
    along(p, a.way, x, y);
    a.way += elapsed < 100 ? elapsed : 100;
    // Two legs are one round; the number must not grow without end.
    const uint32_t round = 2 * (uint32_t(p.time) + p.wait);
    if (p.way == Way::Once ? a.way > p.time : a.way >= round) a.way = p.way == Way::Once ? p.time : a.way - round;
    along(p, a.way, nx, ny);
    const int dx = nx - x, dy = ny - y;
    if (!dx && !dy) return;
    const bool solid = a.parts->solid, holds = (solid || a.parts->through) && a.enabled(Box_);
    const int32_t top = a.y;
    a.ghost = true;
    a.x += dx; a.y += dy;
    for (unsigned i=0; holds && i<capacity; ++i) {
      Actor &b = actors[i];
      if (&b == &a || !b.alive() || !b.width || !b.height || b.onScreen()) continue;
      const Parts *q = b.parts;
      if (q && (q->path || (q->solid && !q->body))) continue;
      const bool rides = b.y + b.height == top && b.vy >= 0 && !b.drop && b.x < a.x - dx + a.width && a.x - dx < b.x + b.width;
      const bool pushed = solid && b.x < a.x + a.width && a.x < b.x + b.width && b.y < a.y + a.height && a.y < b.y + b.height &&
                          (b.def->count || (q && q->body));
      if (rides || pushed) move(b, dx, dy);
    }
    a.ghost = false;
  }
  void travel() {
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (runs(a) && a.parts && a.parts->path && a.enabled(Path_)) follow(a, *a.parts->path);
    }
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (runs(a) && a.parts && a.parts->body && a.enabled(Body_)) fall(a, *a.parts->body);
    }
  }
  // It has something in the flat world, so that awake2d means it too.
  static bool flat(const Actor &a) {
    const Parts *p = a.parts;
    return !a.onScreen() && !a.place && (a.def->color || a.width || (p && (p->tiles || p->clips || p->shape || p->text || p->bursts)));
  }
  // It lives and its part of the scene does not sleep.
  bool runs(const Actor &a) const { return a.alive() && (a.place ? awake3d : awake2d || !flat(a)); }
  // Timers and the events that nobody else causes.
  void grow(Actor &a) {
    if (a.timer > 0 && (a.timer -= int32_t(elapsed)) <= 0) {
      a.timer = 0;
      run(a, &Behaviour::timer);
    }
    const Parts *p = a.parts;
    if (!p || !a.alive()) return;
    const uint32_t before = a.age;
    a.age += elapsed;
    for (unsigned i=0; i<p->event_count && a.alive(); ++i) {
      const Event &e = p->events[i];
      bool now = false;
      if (e.when == On::Every) {
        // From its own age, so several events of an object keep their own time.
        if (a.age / e.time != before / e.time) fire(a, e);
        continue;
      }
      if (e.when == On::After) {
        if (before < e.time && a.age >= e.time) fire(a, e);
        continue;
      }
      if (e.when == On::Number) now = passes(e);
      else if (e.when == On::Outside) now = !a.onScreen() && !seen(a);
      else if (e.when == On::Wall) now = a.hit;
      else continue;
      const uint16_t bit = uint16_t(1u << i);
      const bool was = a.seen & bit;
      a.seen = now ? a.seen | bit : a.seen & ~bit;
      if (now && !was) fire(a, e);
    }
  }
  // A little more than the screen, so that what appears beside it can come in.
  bool seen(const Actor &a) const {
    constexpr int kNear = 32;
    return a.place || (a.x < view_x + arc::width() + kNear && a.x + a.width > view_x - kNear &&
                       a.y < view_y + arc::height() + kNear && a.y + a.height > view_y - kNear);
  }
  void bear(const Actor &a, const Definition &what, int x, int y) {
    const int dx = a.flip ? a.width - x - what.width : x;
    if (Actor *b = spawn(&what, a.x + dx, a.y + y)) {
      if (a.place && b->place) {
        *b->place = *a.place;
        b->place->x += x; b->place->y += y;
      }
      if (a.flip) { b->vx = -b->vx; b->flip = !b->flip; }
    }
  }
  // A number from 0 to below - 1.
  int random(int below) { return below > 0 ? int(chance(below)) : 0; }
  // Pixels between the middles of two objects.
  static int distance(const Actor &a, const Actor &b) {
    const int64_t x = a.x + a.width / 2 - b.x - b.width / 2, y = a.y + a.height / 2 - b.y - b.height / 2;
    uint64_t square = uint64_t(x * x + y * y), root = 0;
    for (uint64_t bit = 1ull << 32; bit; bit >>= 1)
      if ((root + bit) * (root + bit) <= square) root += bit;
    return int(root);
  }

  // ---- Events, animation and sounds

  // The events of an object that wait for this. `other` is what it touches.
  void fire(Actor &a, On when, Actor *other = nullptr, uint16_t pressed = 0) {
    for (unsigned i=0; a.parts && i<a.parts->event_count; ++i) {
      const Event &e = a.parts->events[i];
      if (e.when != when || (when == On::Button && !(pressed & e.button)) || (e.tag && other && !other->tagged(e.tag))) continue;
      fire(a, e, other);
    }
  }
  void fire(Actor &a, const Event &e, Actor *other = nullptr) {
    if (!a.enabled(Events_) || !passes(e)) return;
    for (unsigned i=0; i<e.count; ++i) act(a, e.acts[i], other);
  }
  void act(Actor &a, const Act &c, Actor *other) {
    // An object that is not active can still be brought back.
    Actor *who = c.who == Who::Self ? &a : c.who == Who::Other ? other :
                 c.object >= 0 && c.object < level->count && actors[c.object].def && !actors[c.object].removed ? actors + c.object : nullptr;
    const auto *sound = static_cast<const ArcSample *>(c.data);
    const auto *song = static_cast<const ArcSong *>(c.data);
    switch (c.what) {
      case Do::Spawn: if (who) bear(*who, *static_cast<const Definition *>(c.data), c.x, c.y); break;
      case Do::Remove: if (who) remove(*who); break;
      case Do::Show: case Do::Hide: if (who) who->visible = c.what == Do::Show; break;
      case Do::Wake: case Do::Sleep: if (who) setActive(*who, c.what == Do::Wake); break;
      case Do::Enable: case Do::Disable: if (who) who->enable(uint32_t(c.amount), c.what == Do::Enable); break;
      case Do::Add: numbers[c.x] += c.amount; break;
      case Do::Set: numbers[c.x] = c.amount; break;
      case Do::Sound: scene::play(sound, uint32_t(c.amount), c.x, c.y); break;
      case Do::Music: scene::play(song, uint32_t(c.amount), c.x); break;
      case Do::StopSound: scene::stop(sound); break;
      case Do::StopMusic: scene::stop(song); break;
      case Do::Burst: if (who) emit(*who); break;
      case Do::Camera: if (who) look(*who); break;
      case Do::Call: if (who) send(*who, static_cast<const char *>(c.data)); break;
    }
  }
  void show(Actor &a, int clip, bool held) {
    a.held = held;
    if (clip == a.clip) return;
    a.clip = clip;
    a.step = a.clock = 0;
    if (clip >= 0) scene::play(a.parts->clips[clip].sound);
  }
  // Shows a clip until it ends, or until another call when it loops.
  bool animate(Actor &a, const char *name) {
    for (int i=0; a.parts && i<a.parts->clip_count; ++i)
      if (!strcmp(a.parts->clips[i].name, name)) {
        if (i != a.clip || !a.held) { a.clip = -1; show(a, i, true); }
        return true;
      }
    return false;
  }
  void release(Actor &a) { a.held = false; }  // conditions choose the clip again
  void advance(Actor &a) {
    const Parts *p = a.parts;
    if (!p || !p->clip_count) return;
    const int dx = a.x - a.last_x, dy = a.y - a.last_y;
    a.last_x = a.x; a.last_y = a.y;
    if (a.clip >= 0) {
      const Clip &c = p->clips[a.clip];
      a.clock += elapsed < 1000 ? elapsed : 1000;
      while (c.ms && a.clock >= c.ms) {
        a.clock -= c.ms;
        if (a.step + 1 < c.count) ++a.step;
        else if (c.loop) a.step = 0;
        else {
          a.clock = 0;
          if (c.next >= 0) show(a, c.next, false);
          else a.held = false;
          break;
        }
      }
    }
    if (a.held) return;
    for (int i=0; i<p->clip_count; ++i) {
      const When when = p->clips[i].when;
      if ((when == When::Rising && dy < 0) || (when == When::Falling && dy > 0) ||
          (when == When::Moving && dx) || (when == When::Still && !dx && !dy)) {
        show(a, i, false);
        return;
      }
    }
    if (a.clip < 0) show(a, 0, false);
  }

  // ---- Particles

  uint32_t chance(uint32_t below) {
    dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5;
    return below ? dice % below : 0;
  }
  // Sine of whole degrees, 256 = 1.
  static int sine(int degrees) {
    degrees = (degrees % 360 + 360) % 360;
    const int half = degrees % 180, bow = half * (180 - half);
    const int value = 1024 * bow / (40500 - bow);
    return degrees < 180 ? value : -value;
  }
  // At most kParticles live at once; more are left out.
  void burst(const Actor &a, const Burst &b, unsigned count) {
    for (unsigned i=0; particles && i<kParticles && count; ++i) {
      Particle &p = particles[i];
      if (p.left) continue;
      --count;
      const int angle = b.direction - b.spread / 2 + int(chance(b.spread + 1u));
      // Half to full speed and life, so that they do not fly as a ring.
      const int speed = b.speed / 2 + int(chance(b.speed / 2 + 1u));
      p.x = (a.x + a.width / 2) * 256;
      p.y = (a.y + a.height / 2) * 256;
      p.vx = speed * sine(angle + 90);
      p.vy = -speed * sine(angle);
      p.gravity = b.gravity;
      p.order = a.parts->layer ? a.parts->layer->order : 0;
      p.left = uint16_t(b.life / 2 + chance(b.life / 2 + 1u) + 1);
      p.size = b.size; p.color = b.color;
      p.fixed = a.onScreen();
    }
  }
  // Lets the object's Particles fly: all that do not fly always.
  void emit(const Actor &a) {
    for (unsigned i=0; a.parts && a.enabled(Particles_) && i<a.parts->burst_count; ++i)
      if (!a.parts->bursts[i].always) burst(a, a.parts->bursts[i], a.parts->bursts[i].count);
  }
  void fly() {
    const int ms = elapsed < 100 ? int(elapsed) : 100;
    const uint32_t before = clock;
    clock += ms;
    if (!particles) return;
    for (unsigned i=0; i<kParticles; ++i) {
      Particle &p = particles[i];
      if (!p.left) continue;
      p.left = p.left > ms ? uint16_t(p.left - ms) : 0;
      p.vy += p.gravity * 256 * ms / 1000;
      p.x += p.vx * ms / 1000;
      p.y += p.vy * ms / 1000;
    }
    for (unsigned i=0; i<capacity; ++i) {
      const Actor &a = actors[i];
      if (!runs(a) || !a.visible || !a.parts || !a.enabled(Particles_)) continue;
      for (unsigned j=0; j<a.parts->burst_count; ++j) {
        const Burst &b = a.parts->bursts[j];
        if (b.always) burst(a, b, clock * b.count / 1000 - before * b.count / 1000);
      }
    }
  }

  // ---- Screens

  void anchor(int code, int &x, int &y) const {
    const int n = code - OnScreen;
    x += n % 3 * arc::width() / 2;
    y += n / 3 * arc::height() / 2;
  }
  static const char *words(const Text &l) {
    const char *s = l.strings ? arc::tr(*l.strings, l.key) : l.text;
    return s ? s : "";
  }
  void write(const Actor &a, int x, int y, uint32_t color) {
    const Text &l = *a.parts->text;
    const char *s = words(l);
    char line[96];
    unsigned n = 0;
    for (; *s && n + 13 < sizeof line; ) {
      int32_t value = 0;
      unsigned skip = 0;
      if (s[0] == '{' && s[1] == '}') {
        const Actor *who = l.value >= 0 && l.value < level->count ? actors + l.value : nullptr;
        value = who ? who->state : 0;
        skip = 2;
      } else if (s[0] == '{') {  // a number of the game by its name
        for (unsigned i=0; i<named && !skip; ++i) {
          const unsigned size = strlen(names[i].name);
          if (!strncmp(s + 1, names[i].name, size) && s[1 + size] == '}') { value = numbers[i]; skip = size + 2; }
        }
      }
      if (skip) {
        s += skip;
        char digits[11];
        unsigned d = 0;
        uint32_t left = value < 0 ? 0u - uint32_t(value) : uint32_t(value);
        do { digits[d++] = '0' + left % 10; left /= 10; } while (left);
        if (value < 0) line[n++] = '-';
        while (d) line[n++] = digits[--d];
      } else {
        line[n++] = *s++;
      }
    }
    // Do not end inside a character.
    if (*s) while (n && (uint8_t(*s) & 0xC0) == 0x80) { --s; --n; }
    line[n] = 0;
    arc::text(line, x, y, color, l.align);
  }
  bool selectable(int slot) {
    const Actor *a = at(slot);
    return a && a->visible && a->parts && a->parts->button && a->enabled(Button_);
  }
  void navigate(uint16_t pressed) {
    if (!selectable(focus)) {
      focus = -1;
      for (int i=0; i<level->count; ++i)
        if (selectable(i) && (focus < 0 || (actors[i].parts->button->first && !actors[focus].parts->button->first))) focus = i;
    }
    if (focus < 0) return;
    Actor &a = actors[focus];
    const int dx = int(bool(pressed & ARC_BTN_RIGHT)) - int(bool(pressed & ARC_BTN_LEFT));
    const int dy = int(bool(pressed & ARC_BTN_DOWN)) - int(bool(pressed & ARC_BTN_UP));
    if (dx || dy) {
      int best = -1;
      int32_t nearest = INT32_MAX;
      for (int i=0; i<level->count; ++i) {
        if (i == focus || !selectable(i)) continue;
        const int32_t ox = actors[i].x - a.x, oy = actors[i].y - a.y;
        const int32_t ahead = dy ? oy * dy : ox * dx, aside = dy ? ox : oy;
        const int32_t far = ahead + 2 * (aside < 0 ? -aside : aside);
        if (ahead > 0 && far < nearest) { nearest = far; best = i; }
      }
      if (best >= 0) focus = best;
    } else if (pressed & ARC_BTN_A) {
      const int target = a.parts->button->target;
      fire(a, On::Press);
      run(a, &Behaviour::press);
      if (target >= 0) enter(target, nullptr, 0);
    }
  }
  // Shakes the view by up to `size` pixels for `ms`.
  void shake(int size, int ms) {
    shake_size = size < 0 ? 0 : size > 255 ? 255 : uint8_t(size);
    shaking = ms < 0 ? 0 : ms > 60000 ? 60000 : uint16_t(ms);
  }
  static int lag(int from, int to, int free) {
    return to > from + free / 2 ? to - free / 2 : to < from - free / 2 ? to + free / 2 : from;
  }
  int glide(int from, int to, int smooth) const {
    const int way = to - from, step = way * int(elapsed) / int(smooth + elapsed);
    return from + (step ? step : way > 0 ? 1 : way < 0 ? -1 : 0);
  }
  // Moves the view of the flat world after its camera.
  void follow(bool now = false) {
    const Actor *eye = deep ? nullptr : at(camera);
    if (const Camera *c = eye && eye->parts ? eye->parts->camera : nullptr) {
      const Actor *who = c->follow < 0 ? eye : at(c->follow);
      if (!who) return shudder();
      const int w = arc::width(), h = arc::height();
      const int mx = who->x + who->width / 2, my = who->y + who->height / 2;
      eye_x = now ? mx : lag(eye_x, mx, c->free_x);
      eye_y = now ? my : lag(eye_y, my, c->free_y);
      int x = eye_x - w / 2, y = eye_y - h / 2;
      if (level->width) {
        x = level->width <= w ? (level->width - w) / 2 : x < 0 ? 0 : x > level->width - w ? level->width - w : x;
        // A level lower than the screen stands on its bottom edge.
        y = level->height <= h ? level->height - h : y < 0 ? 0 : y > level->height - h ? level->height - h : y;
      }
      const bool slow = c->smooth && !now && elapsed;
      view_x = slow ? glide(view_x, x, c->smooth) : x;
      view_y = slow ? glide(view_y, y, c->smooth) : y;
    }
    shudder();
  }
  void shudder() {
    camera_x = view_x; camera_y = view_y;
    if (!shaking) return;
    shaking = shaking > elapsed ? uint16_t(shaking - elapsed) : 0;
    camera_x += random(2 * shake_size + 1) - shake_size;
    camera_y += random(2 * shake_size + 1) - shake_size;
  }

  // ---- Life of a scene

  // Releases a picture that no object uses any more.
  void drop(int32_t image) {
    if (image <= 0) return;
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].image == image) return;
    sys().gfx->release(image);
  }
  // Frees the copies of components that a script has changed.
  template <class T> static void lose(const Actor &a) {
    constexpr auto at = Held<T>::at;
    if (a.parts->*at != a.def->parts->*at) sys().memory->free(const_cast<T *>(a.parts->*at));
  }
  void destroy(Actor &a) {
    if (a.created && a.def)
      run(a, [&](const Behaviour &b) { if (b.destroy) b.destroy(*this, a); });
    const int32_t image = a.image;
    if (a.def && a.parts != a.def->parts) {
      lose<Text>(a); lose<Button>(a); lose<Layer>(a); lose<Shape>(a); lose<Body>(a); lose<Path>(a); lose<Camera>(a);
      if (a.parts->space != a.def->parts->space) sys().memory->free(const_cast<Space *>(a.parts->space));
      sys().memory->free(const_cast<Parts *>(a.parts));
    }
    void *rooms[] = {a.cells, a.art, a.own, a.words};
    for (void *p : rooms) if (p) sys().memory->free(p);
    forget(&a - actors);
    a = {};
    drop(image);
  }
  void unload() {
    leaving = true;
    for (int i = 0; i < Voices::kCount; ++i)
      if (voices().repeats[i]) scene::stop(voices().sound[i]);
    for (unsigned i=capacity; i>0; --i) destroy(actors[i-1]);
    // A clip may have drawn from a sheet other than the last one.
    for (unsigned i=0; level && i<level->count; ++i) {
      const Parts *p = level->objects[i].parts;
      for (unsigned j=0; p && j<p->clip_count; ++j) {
        const int32_t image = arc::image(*(mono ? p->clips[j].mono : p->clips[j].color));
        if (image > 0) sys().gfx->release(image);
      }
    }
    if (particles) sys().memory->free(particles);
    if (pairs) sys().memory->free(pairs);
    particles = nullptr;
    pairs = nullptr;
    pair_count = 0;
    if (space) engine3->unload(*this);
    if (actors) sys().memory->free(actors);
    actors = nullptr;
    level = nullptr;
    capacity = 0;
    leaving = false;
  }
  // Tiles that change need memory of their own. Without it the layer stays as it was drawn.
  void prepare(Actor &a) {
    const Tiles *t = a.parts ? a.parts->tiles : nullptr;
    if (!t || (!t->changes && !t->moving_count)) return;
    const size_t size = size_t(t->map.cols) * t->map.rows;
    if (t->changes && !a.cells && (a.cells = static_cast<uint8_t *>(sys().memory->alloc(size, 1)))) memcpy(a.cells, t->map.map, size);
    if (t->moving_count && !a.art) a.art = static_cast<uint8_t *>(sys().memory->alloc(size, 1));
    if (a.art) redraw(a);
  }
  void activate() {
    // Snapshot queued spawns so callbacks cannot recursively activate more.
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (a.def && !a.active && !a.removed) a.active = true;
    }
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (a.alive() && !a.created) {
        a.created = true;
        prepare(a);
        fire(a, On::Start);
        run(a, &Behaviour::create);
      }
    }
  }
  bool load(unsigned index, int32_t transfer, const char *object = nullptr) {
    if (index >= count) return false;
    unload();
    save();
    pending = -1;
    carry = transfer;
    arrival = object;
    camera = -1;
    deep = false;
    awake2d = awake3d = true;
    elapsed = 0;
    focus = -1;
    camera_x = camera_y = view_x = view_y = 0;
    shaking = 0;
    clock = 0;
    dice = sys().core->random32() | 1u;
    level = levels + index;
    opening = level->fade;
    closing = 0;
    capacity = unsigned(level->count) + spare;
    if (capacity) {
      actors = static_cast<Actor *>(sys().memory->alloc(sizeof(Actor)*capacity, 0));
      if (!actors) { capacity = 0; level = nullptr; return false; }
      for (unsigned i=0; i<capacity; ++i) actors[i] = {};
    }
    if (level->particles) {
      // Only a decoration: without memory for them the scene goes on.
      particles = static_cast<Particle *>(sys().memory->alloc(sizeof(Particle)*kParticles, 0));
      for (unsigned i=0; particles && i<kParticles; ++i) particles[i] = {};
    }
    for (unsigned i=0; i<level->count; ++i) {
      auto &d = level->objects[i];
      int x = d.x, y = d.y;
      if (d.anchor != InWorld) anchor(d.anchor, x, y);
      actors[i] = fresh(&d, x, y);
    }
    if (level->depth && engine3 && !engine3->load(*this)) return false;
    if (level->camera >= 0) look(actors[level->camera]);
    activate();
    if (deep) engine3->aim(*this);
    else follow(true);
    return true;
  }
  // Objects that touch: which one notices which other. Kept for one more frame, to tell a
  // new touch from one that lasts and from one that has ended.
  struct Pair { uint16_t a, b; bool now; };
  static constexpr unsigned kPairs = 96;
  Pair *pairs = nullptr;
  unsigned pair_count = 0;
  void meet(Actor &a, Actor &b) {
    const Parts *p = a.parts;
    if (p && p->touches && !b.tagged(p->touches)) return;
    if (!a.def->count && !(p && p->event_count)) return;  // nobody would hear of it
    if (!pairs && !(pairs = static_cast<Pair *>(sys().memory->alloc(sizeof(Pair) * kPairs, 0)))) return;
    const unsigned i = &a - actors, j = &b - actors;
    unsigned at = 0;
    while (at < pair_count && (pairs[at].a != i || pairs[at].b != j)) ++at;
    if (at < pair_count) pairs[at].now = true;
    else {
      if (pair_count == kPairs) return;
      pairs[pair_count++] = {uint16_t(i), uint16_t(j), true};
      fire(a, On::Touch, &b);
      meeting(a, b, &Behaviour::touch);
    }
    if (b.alive()) meeting(a, b, &Behaviour::stay);
  }
  void meeting(Actor &a, Actor &b, Meeting Behaviour::*hook) {
    run(a, [&](const Behaviour &does) { if (does.*hook && a.alive()) (does.*hook)(*this, a, b); });
  }
  // The pairs that did not touch in this frame.
  void part() {
    for (unsigned i=0; i<pair_count; ) {
      Pair &p = pairs[i];
      Actor &a = actors[p.a], &b = actors[p.b];
      // What sleeps still touches.
      if (p.now || (a.alive() && b.alive() && (!runs(a) || !runs(b)))) { p.now = false; ++i; continue; }
      p = pairs[--pair_count];
      if (!a.alive() || !b.alive()) continue;
      fire(a, On::Leave, &b);
      meeting(a, b, &Behaviour::leave);
    }
  }
  void forget(unsigned slot) {
    for (unsigned i=0; i<pair_count; )
      if (pairs[i].a == slot || pairs[i].b == slot) pairs[i] = pairs[--pair_count];
      else ++i;
  }
  // Calls put(x, y) for every place on the screen where the object shows.
  template <class Put> static void over(const Layer *l, int x, int y, int w, int h, Put put) {
    const bool wide = l && l->repeat_x && w > 0, high = l && l->repeat_y && h > 0;
    if (wide && (x %= w) > 0) x -= w;
    if (high && (y %= h) > 0) y -= h;
    do {
      int at = x;
      do put(at, y); while (wide && (at += w) < arc::width());
    } while (high && (y += h) < arc::height());
  }
  void figure(const Shape &s, int x, int y) const {
    const int w = s.width, h = s.height;
    const uint32_t color = mono ? s.mono : s.color;
    if (s.form == Form::Rect) s.fill ? arc::fillRect(x, y, w, h, color) : arc::rect(x, y, w, h, color);
    else if (s.form == Form::Circle) {
      const int r = (w - 1) / 2;
      s.fill ? arc::fillCircle(x + r, y + r, r, color) : arc::circle(x + r, y + r, r, color);
    } else if (s.form == Form::Line) arc::line(x, y, x + w - 1, y + h - 1, color);
    else arc::line(x, y + h - 1, x + w - 1, y, color);
  }
  void paint(Actor &a) {
    const Parts *p = a.parts;
    const Layer *layer = p ? p->layer : nullptr;
    const bool fixed = a.onScreen();
    const int cx = fixed ? 0 : layer ? camera_x * layer->move_x / 100 : camera_x;
    const int cy = fixed ? 0 : layer ? camera_y * layer->move_y / 100 : camera_y;
    arc::camera(cx, cy);
    const int sx = a.x - cx, sy = a.y - cy;
    const bool drawn = a.enabled(Look_);
    if (p && p->tiles && drawn) {
      const ArcSprite *tiles = mono ? p->tiles->mono : p->tiles->color;
      ArcTilemap map = p->tiles->map;
      map.map = a.art ? a.art : cellsOf(a);
      if (!a.image) a.image = arc::image(*tiles);
      if (a.image > 0) over(layer, sx, sy, map.cols * map.tile_w, map.rows * map.tile_h,
                            [&](int x, int y) { arc::tilemap(a.image, map, x + cx, y + cy); });
    }
    if (p && p->shape && drawn) over(layer, sx, sy, p->shape->width, p->shape->height, [&](int x, int y) { figure(*p->shape, x, y); });
    const bool button = p && p->button && a.enabled(Button_), focused = button && focus == &a - actors;
    if (button && a.width) {
      const uint32_t color = p->text ? p->text->color : 7;
      if (focused) arc::fillRect(sx, sy, a.width, a.height, color);
      else arc::rect(sx, sy, a.width, a.height, color);
    }
    const Clip *clip = p && a.clip >= 0 ? p->clips + a.clip : nullptr;
    const ArcSprite *image = !drawn ? nullptr : a.skin ? a.skin : clip ? (mono ? clip->mono : clip->color) : mono ? a.def->mono : a.def->color;
    if (image) {
      // Clips of one object may use several sheets; the engine returns the same handle for the same one.
      const int32_t handle = clip && !a.skin ? arc::image(*image) : a.image ? a.image : arc::image(*image);
      a.image = handle;
      const unsigned frame = clip && !a.skin ? clip->frames[a.step] : a.frame;
      if (handle > 0) over(layer, sx, sy, image->w, image->h, [&](int x, int y) {
        draw(handle, frame, x + cx, y + cy, a.flip ? ARC_FLIP_X : 0);
      });
    }
    if (p && p->text && a.enabled(Text_)) {
      const Text &l = *p->text;
      int x = sx, y = sy;
      if (a.width) {
        x += l.align == ARC_ALIGN_CENTER ? a.width / 2 : l.align == ARC_ALIGN_RIGHT ? a.width - 3 : 3;
        y += (a.height - 7) / 2;
      }
      write(a, x, y, focused && a.width ? 0 : l.color);
    }
    run(a, &Behaviour::draw);
  }
  // Everything on the screen, from the lowest order to the highest.
  void picture() {
    clear(mono ? level->background_mono : level->background);
    int order = INT16_MIN;
    // Through a Camera3D the models are drawn, over what is on the screen with a lower order
    // than 0. Through a flat camera the flat world is, and the 3D driver has nothing to do.
    bool models = deep;
    for (bool more = true; more; ) {
      if (models && order >= 0) { arc::camera(0, 0); engine3->draw(*this); models = false; }
      int next = INT16_MAX + 1;
      auto now = [&](int its) {
        if (its > order && its < next) next = its;
        return its == order;
      };
      for (unsigned i=0; i<capacity; ++i) {
        Actor &a = actors[i];
        if (!a.alive() || !a.visible || a.place || (deep && !a.onScreen())) continue;
        if (now(a.parts && a.parts->layer ? a.parts->layer->order : 0)) paint(a);
      }
      for (unsigned i=0; particles && i<kParticles; ++i) {
        const Particle &p = particles[i];
        if (p.left && (p.fixed || !deep) && now(p.order))
          arc::fillRect(p.x / 256 - (p.fixed ? 0 : camera_x), p.y / 256 - (p.fixed ? 0 : camera_y), p.size, p.size, p.color);
      }
      more = next <= INT16_MAX;
      order = next;
    }
    arc::camera(0, 0);
    if (models) engine3->draw(*this);
    if (level->fade) shutter(pending >= 0 ? closing : opening);
  }
  // Covers `ms` of level->fade: all of the screen at the end.
  void shutter(unsigned ms) {
    if (!ms) return;
    const int w = arc::width(), h = arc::height(), step = level->blinds ? 8 : h;
    const int part = ms >= level->fade ? step : int(step * ms / level->fade);
    if (level->blinds) {
      for (int y=0; y<h; y+=step) arc::fillRect(0, y, w, part, level->fade_color);
    } else {
      const int half = (part + 1) / 2;
      arc::fillRect(0, 0, w, half, level->fade_color);
      arc::fillRect(0, h - half, w, half, level->fade_color);
    }
  }
  bool touchable(const Actor &a) const { return runs(a) && !a.place && a.width && a.height && !a.onScreen() && a.enabled(Box_); }
  void frame(uint32_t dt, uint16_t pressed, bool mono_panel) {
    elapsed = dt;
    mono = mono_panel;
    if (pending >= 0 && level->fade) {
      // The old scene stands still while it closes.
      closing = dt < unsigned(level->fade - closing) ? uint16_t(closing + dt) : level->fade;
      picture();
      endFrame();
      return;
    }
    opening = opening > dt ? uint16_t(opening - dt) : 0;
    activate();
    navigate(pressed);
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (pressed && runs(a)) fire(a, On::Button, nullptr, pressed);
      if (runs(a)) run(a, &Behaviour::update);
    }
    travel();
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (!touchable(a)) continue;
      for (unsigned j=i+1; j<capacity && a.alive(); ++j) {
        Actor &b = actors[j];
        if (!touchable(b)) continue;
        if (int64_t(a.x)+a.width <= b.x || int64_t(b.x)+b.width <= a.x ||
            int64_t(a.y)+a.height <= b.y || int64_t(b.y)+b.height <= a.y) continue;
        meet(a, b);
        if (b.alive()) meet(b, a);  // also when `a` has just removed itself
      }
    }
    if (space) engine3->step(*this);
    part();
    follow();
    for (unsigned i=0; i<capacity; ++i)
      if (runs(actors[i])) grow(actors[i]);
    for (unsigned i=0; i<capacity; ++i)
      if (runs(actors[i])) advance(actors[i]);
    fly();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].art && turns(actors[i])) redraw(actors[i]);
    picture();
    endFrame();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].removed) destroy(actors[i]);
  }
};
} // namespace arc::scene

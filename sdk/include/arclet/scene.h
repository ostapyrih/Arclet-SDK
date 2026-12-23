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
struct Behaviour {
  Hook create = nullptr;
  Hook update = nullptr;
  void (*contact)(World &, Actor &, Actor &) = nullptr;
  Hook draw = nullptr;
  Hook destroy = nullptr;
  Hook press = nullptr;  // A on the focused Button of this object
  Hook timer = nullptr;  // actor.timer has run out
};

// ---- What the author sets. The scene compiler writes these tables.

enum class Kind : uint8_t { Int, Bool, Object, Sprite, Sound, Music, Scene, Prefab };
struct Field { const char *name; int32_t value; Kind kind; const void *data = nullptr, *mono = nullptr; };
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
enum class Event : uint8_t { Start, Touch, Remove, Press };
// Plays, or stops, one sound or song.
struct Cue {
  Event event;
  const ArcSample *sound;
  const ArcSong *music;
  uint8_t volume;
  int8_t pan;
  bool repeat, stop;
};
// "{}" in the text shows the state of the object in `value`.
struct Label {
  const char *text;
  const ArcStrings *strings;
  uint16_t key;
  uint8_t color, align;
  int16_t value;
};
struct Button { int16_t target; bool first; };
// `who` on the box goes to the scene `target` and appears at its object `entry`.
struct Exit { uint16_t target, button; int16_t entry, who; };
// How an object is placed among the others and against the camera.
struct Layer {
  int16_t order;         // higher is drawn later; objects of one order as in the list
  uint8_t move_x, move_y;  // percent of the camera's way: 100 with the world, 0 not at all
  bool repeat_x, repeat_y;  // side by side over the whole screen
};
enum class Form : uint8_t { Rect, Circle, Line, Rise };  // Rise: a line from the bottom left
struct Shape { Form form; bool fill; uint8_t color, mono; uint16_t width, height; };  // colours on Color and Mono
enum class Emit : uint8_t { Start, Touch, Remove, Press, Always, Script };
// Dots that fly out of the middle of the object's Box, or of its position.
struct Burst {
  Emit when;
  uint8_t count, size, color;  // Always: count in a second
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
struct Count { Event event; uint16_t value; bool set; int32_t amount; };
enum class Test : uint8_t { Least, Less, Equal };
// The object is in the scene only while this is true.
struct Condition { uint16_t value; Test test; int32_t amount; };
enum class Birth : uint8_t { Start, Touch, Remove, Press, Every };
struct Spawner { Birth when; const Definition *what; uint16_t every; int16_t x, y; };
// When the object leaves the scene by itself.
struct Life { uint16_t time; bool outside, wall, touch; };
struct Parts {
  const Tiles *tiles = nullptr;
  const Clip *clips = nullptr;
  const Cue *cues = nullptr;
  const Label *label = nullptr;
  const Button *button = nullptr;
  const Exit *exit = nullptr;
  uint8_t clip_count = 0, cue_count = 0;
  bool solid = false;
  int16_t arrives = -1;  // an Entry: this object comes in here
  const Layer *layer = nullptr;
  const Shape *shape = nullptr;
  const Burst *bursts = nullptr;
  uint8_t burst_count = 0;
  bool through = false;  // stops only what falls on it
  const char *tag = nullptr, *touches = nullptr;  // touches: notices only objects with this tag
  const Body *body = nullptr;
  const Path *path = nullptr;
  const Life *life = nullptr;
  const Count *counts = nullptr;
  const Condition *conditions = nullptr;
  const Spawner *spawners = nullptr;
  uint8_t count_count = 0, condition_count = 0, spawner_count = 0;
  const Space *space = nullptr;  // the object is in 3D
};
enum : uint8_t { InWorld = 0, OnScreen = 1 };  // then 9 anchors, left to right, top to bottom
struct Definition {
  const char *id;
  const Behaviour *script;
  const Field *fields;
  const ArcSprite *color, *mono;
  const Parts *parts;
  int16_t x, y;
  uint16_t width, height;
  uint16_t count;
  uint8_t anchor;
  bool visible;
  uint16_t frame = 0;  // of the sprite
  bool flip = false;
};
struct Route { uint16_t button, target; };
struct Level {
  const char *id;
  const Definition *objects;
  const Route *routes;
  uint16_t count, buttons;
  int16_t camera;          // the object the view follows, or -1
  uint16_t width, height;  // of the tile layers; 0 without them
  uint8_t background = 0, background_mono = 0;
  bool particles = false;
  // The scene opens and closes with this; ms 0 = at once.
  uint16_t fade = 0;
  uint8_t fade_color = 0;
  bool blinds = false;     // strips over the whole screen instead of a curtain
  uint16_t smooth = 0;          // ms the view takes to come near its object
  uint16_t free_x = 0, free_y = 0;  // the object moves this far without the view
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

struct Actor {
  const Definition *def;
  int32_t x, y;
  uint16_t width, height;  // nonzero dimensions enable contact
  int32_t state, image;
  bool active, removed, created;
  bool visible;            // false: neither the sprite nor the draw hook runs
  bool flip;               // draw the sprite mirrored
  uint16_t frame;          // the picture of the sprite, without animation
  bool touching, touched;  // contact in this frame and in the previous one
  bool held;               // the current clip was chosen by a script
  int8_t clip;             // -1 without animation
  uint16_t step, clock;    // position in the clip, ms in this frame
  int32_t last_x, last_y;
  int32_t vx, vy;          // speed of its Body, pixels in a second
  int32_t timer;           // ms until the timer hook; 0 = off
  bool drop;               // falls through what stops only from above
  uint8_t hit;             // the sides its Body or Path hit in this frame
  // The rest belongs to the scene.
  bool away, ghost;        // its Condition is not true; does not stop others now
  int32_t part_x, part_y, pull;
  uint32_t age, way;
  uint8_t *cells, *art;    // a layer that changes: its tiles, and what is drawn
  Place *place;            // of an object in 3D, else null; x and y are not used then

  const Field *field(const char *name, Kind kind) const {
    for (unsigned i=0; i<def->count; ++i) {
      const auto &f = def->fields[i];
      if (f.kind == kind && !strcmp(name, f.name)) return &f;
    }
    return nullptr;
  }
  // The values the author set for this object, by the names of the script's fields.
  int32_t integer(const char *name) const {
    auto f = field(name, Kind::Int);
    return f ? f->value : 0;
  }
  bool boolean(const char *name) const {
    auto f = field(name, Kind::Bool);
    return f && f->value;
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
  // An object that world.spawn(...) can make.
  const Definition *prefab(const char *name) const {
    auto f = field(name, Kind::Prefab);
    return f ? static_cast<const Definition *>(f->data) : nullptr;
  }
  // False once it is removed, and while its Condition is not true.
  bool alive() const { return def && active && !removed && !away; }
  bool onScreen() const { return def->anchor != InWorld; }
  // Whether the object has this script: other.is(game_scripts::Coin).
  bool is(const Behaviour &script) const { return def && def->script == &script; }
  // The tag of its Box.
  bool tagged(const char *tag) const {
    return def && def->parts && def->parts->tag && !strcmp(def->parts->tag, tag);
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
  bool (*meets)(const World &, const Actor &, const Actor &);  // their Box3D touch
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
  int nextEntry = -1;
  bool leaving = false, mono = false;
  int camera_x = 0, camera_y = 0;
  int focus = -1;  // the slot of the focused Button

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
  bool met(const Actor &a) const {
    const Parts *p = a.def->parts;
    for (unsigned i=0; p && i<p->condition_count; ++i) {
      const Condition &c = p->conditions[i];
      const int32_t v = numbers[c.value];
      if (!(c.test == Test::Least ? v >= c.amount : c.test == Test::Less ? v < c.amount : v == c.amount)) return false;
    }
    return true;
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
  // Opens another scene after this frame. The number arrives there as carry.
  bool go(const char *id, int32_t transfer = 0) {
    if (!id) return false;
    for (unsigned i=0; i<count; ++i)
      if (!strcmp(levels[i].id, id)) return enter(i, -1, transfer);
    return false;
  }
  // The next scene can be loaded: the old one has closed.
  bool ready() const { return pending >= 0 && (!level || closing >= level->fade); }
  bool enter(unsigned scene, int entry, int32_t transfer) {
    if (leaving || pending >= 0 || scene >= count) return false;
    pending = scene;
    nextEntry = entry;
    nextCarry = transfer;
    closing = 0;
    return true;
  }
  // The same scene from its beginning.
  bool restart() { return level && enter(level - levels, -1, carry); }

  static Actor fresh(const Definition *d, int32_t x, int32_t y) {
    Actor a{};
    a.def = d; a.x = a.last_x = x; a.y = a.last_y = y;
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
    if (leaving || !what) return nullptr;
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
    if (!a.removed) cue(a, Event::Remove);
    a.removed = true;
  }

  // ---- Solid tiles and boxes

  static const uint8_t *cellsOf(const Actor &layer) {
    return layer.cells ? layer.cells : layer.def->parts->tiles->map.map;
  }
  // The place of a point of the level in the tiles of a layer, or -1.
  static int cellAt(const Actor &layer, int x, int y) {
    if (!layer.def->parts || !layer.def->parts->tiles) return -1;
    const ArcTilemap &m = layer.def->parts->tiles->map;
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
    const Tiles &t = *layer.def->parts->tiles;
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
    const Tiles &t = *layer.def->parts->tiles;
    const uint8_t *from = cellsOf(layer);
    for (unsigned i=0; i < unsigned(t.map.cols) * t.map.rows; ++i) {
      layer.art[i] = from[i];
      for (unsigned j=0; j<t.moving_count; ++j)
        if (from[i] == t.moving[j].tile) layer.art[i] = uint8_t(from[i] + clock / t.moving[j].ms % t.moving[j].count);
    }
  }
  bool solidTile(const Actor &layer, int x, int y, int w, int h) const {
    const Tiles &t = *layer.def->parts->tiles;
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
      if (b.def->parts->tiles && solidTile(b, x, y, width, height)) return true;
      if (b.def->parts->solid && x < b.x + b.width && b.x < x + width &&
          y < b.y + b.height && b.y < y + height) return true;
    }
    return false;
  }
  static bool stops(const Actor &b) {
    return b.def && !b.removed && !b.away && !b.ghost && b.def->parts && !b.onScreen();
  }
  // Would something `width` wide with its lowest row at y come down on a floor
  // that stops only from above?
  bool floor(const Actor &a, int x, int y, int width) const {
    if (a.drop) return false;
    for (unsigned i=0; i<capacity; ++i) {
      const Actor &b = actors[i];
      if (&b == &a || !stops(b)) continue;
      const Parts &p = *b.def->parts;
      if (p.through && y == b.y && x < b.x + b.width && b.x < x + width) return true;
      if (!p.tiles || !p.tiles->through) continue;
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
    const bool solid = a.def->parts->solid, holds = solid || a.def->parts->through;
    const int32_t top = a.y;
    a.ghost = true;
    a.x += dx; a.y += dy;
    for (unsigned i=0; holds && i<capacity; ++i) {
      Actor &b = actors[i];
      if (&b == &a || !b.alive() || !b.width || !b.height || b.onScreen()) continue;
      const Parts *q = b.def->parts;
      if (q && (q->path || (q->solid && !q->body))) continue;
      const bool rides = b.y + b.height == top && b.vy >= 0 && !b.drop && b.x < a.x - dx + a.width && a.x - dx < b.x + b.width;
      const bool pushed = solid && b.x < a.x + a.width && a.x < b.x + b.width && b.y < a.y + a.height && a.y < b.y + b.height &&
                          (b.def->script || (q && q->body));
      if (rides || pushed) move(b, dx, dy);
    }
    a.ghost = false;
  }
  void travel() {
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (a.alive() && a.def->parts && a.def->parts->path) follow(a, *a.def->parts->path);
    }
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (a.alive() && a.def->parts && a.def->parts->body) fall(a, *a.def->parts->body);
    }
  }
  // Timers, spawners and the end of a life.
  void grow(Actor &a) {
    if (a.timer > 0 && (a.timer -= int32_t(elapsed)) <= 0) {
      a.timer = 0;
      if (a.def->script && a.def->script->timer) a.def->script->timer(*this, a);
    }
    const Parts *p = a.def->parts;
    if (!p || !a.alive()) return;
    a.age += elapsed;
    for (unsigned i=0; i<p->spawner_count; ++i) {
      const Spawner &s = p->spawners[i];
      if (s.when != Birth::Every) continue;
      // From its own age, so several spawners of an object keep their own time.
      if (a.age / s.every != (a.age - elapsed) / s.every) bear(a, s);
    }
    if (!p->life) return;
    const Life &l = *p->life;
    if ((l.time && a.age >= l.time) || (l.wall && a.hit) || (l.outside && !a.onScreen() && !seen(a))) remove(a);
  }
  // A little more than the screen, so that what appears beside it can come in.
  bool seen(const Actor &a) const {
    constexpr int kNear = 32;
    return a.place || (a.x < view_x + arc::width() + kNear && a.x + a.width > view_x - kNear &&
                       a.y < view_y + arc::height() + kNear && a.y + a.height > view_y - kNear);
  }
  void bear(const Actor &a, const Spawner &s) {
    const int x = a.flip ? a.width - s.x - s.what->width : s.x;
    if (Actor *b = spawn(s.what, a.x + x, a.y + s.y)) {
      if (a.place && b->place) {
        *b->place = *a.place;
        b->place->x += s.x; b->place->y += s.y;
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

  // ---- Animation and sounds

  void cue(const Actor &a, Event event) {
    if (!a.def->parts) return;
    for (unsigned i=0; i<a.def->parts->count_count; ++i) {
      const Count &c = a.def->parts->counts[i];
      if (c.event == event) numbers[c.value] = c.set ? c.amount : numbers[c.value] + c.amount;
    }
    for (unsigned i=0; i<a.def->parts->spawner_count; ++i)
      if (uint8_t(a.def->parts->spawners[i].when) == uint8_t(event)) bear(a, a.def->parts->spawners[i]);
    for (unsigned i=0; i<a.def->parts->burst_count; ++i)
      if (uint8_t(a.def->parts->bursts[i].when) == uint8_t(event)) burst(a, a.def->parts->bursts[i], a.def->parts->bursts[i].count);
    for (unsigned i=0; i<a.def->parts->cue_count; ++i) {
      const Cue &c = a.def->parts->cues[i];
      if (c.event != event) continue;
      if (c.stop) {
        scene::stop(c.sound);
        scene::stop(c.music);
      } else {
        scene::play(c.sound, c.volume, c.pan, c.repeat);
        scene::play(c.music, c.volume, c.pan);
      }
    }
  }
  void show(Actor &a, int clip, bool held) {
    a.held = held;
    if (clip == a.clip) return;
    a.clip = clip;
    a.step = a.clock = 0;
    if (clip >= 0) scene::play(a.def->parts->clips[clip].sound);
  }
  // Shows a clip until it ends, or until another call when it loops.
  bool animate(Actor &a, const char *name) {
    for (int i=0; a.def->parts && i<a.def->parts->clip_count; ++i)
      if (!strcmp(a.def->parts->clips[i].name, name)) {
        if (i != a.clip || !a.held) { a.clip = -1; show(a, i, true); }
        return true;
      }
    return false;
  }
  void release(Actor &a) { a.held = false; }  // conditions choose the clip again
  void advance(Actor &a) {
    const Parts *p = a.def->parts;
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
      p.order = a.def->parts->layer ? a.def->parts->layer->order : 0;
      p.left = uint16_t(b.life / 2 + chance(b.life / 2 + 1u) + 1);
      p.size = b.size; p.color = b.color;
      p.fixed = a.onScreen();
    }
  }
  // Lets the object's Particles fly from a script: the first ones, or by number.
  void emit(const Actor &a, unsigned number = 0) {
    const Parts *p = a.def ? a.def->parts : nullptr;
    if (p && number < p->burst_count) burst(a, p->bursts[number], p->bursts[number].count);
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
      if (!a.alive() || !a.visible || !a.def->parts) continue;
      for (unsigned j=0; j<a.def->parts->burst_count; ++j) {
        const Burst &b = a.def->parts->bursts[j];
        if (b.when == Emit::Always) burst(a, b, clock * b.count / 1000 - before * b.count / 1000);
      }
    }
  }

  // ---- Screens

  void anchor(int code, int &x, int &y) const {
    const int n = code - OnScreen;
    x += n % 3 * arc::width() / 2;
    y += n / 3 * arc::height() / 2;
  }
  static const char *words(const Label &l) {
    const char *s = l.strings ? arc::tr(*l.strings, l.key) : l.text;
    return s ? s : "";
  }
  void write(const Actor &a, int x, int y, uint32_t color) {
    const Label &l = *a.def->parts->label;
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
    return a && a->visible && a->def->parts && a->def->parts->button;
  }
  void navigate(uint16_t pressed) {
    if (!selectable(focus)) {
      focus = -1;
      for (int i=0; i<level->count; ++i)
        if (selectable(i) && (focus < 0 || (level->objects[i].parts->button->first &&
                                           !level->objects[focus].parts->button->first))) focus = i;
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
      cue(a, Event::Press);
      const Button &b = *a.def->parts->button;
      if (a.def->script && a.def->script->press) a.def->script->press(*this, a);
      if (b.target >= 0) enter(b.target, -1, 0);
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
  int glide(int from, int to) const {
    const int way = to - from, step = way * int(elapsed) / int(level->smooth + elapsed);
    return from + (step ? step : way > 0 ? 1 : way < 0 ? -1 : 0);
  }
  void look(bool now = false) {
    const Actor *who = at(level->camera);
    if (who) {
      const int w = arc::width(), h = arc::height();
      const int mx = who->x + who->width / 2, my = who->y + who->height / 2;
      eye_x = now ? mx : lag(eye_x, mx, level->free_x);
      eye_y = now ? my : lag(eye_y, my, level->free_y);
      int x = eye_x - w / 2, y = eye_y - h / 2;
      if (level->width) {
        x = level->width <= w ? (level->width - w) / 2 : x < 0 ? 0 : x > level->width - w ? level->width - w : x;
        // A level lower than the screen stands on its bottom edge.
        y = level->height <= h ? level->height - h : y < 0 ? 0 : y > level->height - h ? level->height - h : y;
      }
      const bool slow = level->smooth && !now && elapsed;
      view_x = slow ? glide(view_x, x) : x;
      view_y = slow ? glide(view_y, y) : y;
    }
    camera_x = view_x; camera_y = view_y;
    if (!shaking) return;
    shaking = shaking > elapsed ? uint16_t(shaking - elapsed) : 0;
    camera_x += random(2 * shake_size + 1) - shake_size;
    camera_y += random(2 * shake_size + 1) - shake_size;
  }

  // ---- Life of a scene

  void destroy(Actor &a) {
    if (a.created && a.def && a.def->script && a.def->script->destroy)
      a.def->script->destroy(*this, a);
    const int32_t image = a.image;
    if (a.cells) sys().memory->free(a.cells);
    if (a.art) sys().memory->free(a.art);
    a = {};
    if (image > 0) {
      for (unsigned i=0; i<capacity; ++i)
        if (actors[i].image == image) return;
      sys().gfx->release(image);
    }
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
    particles = nullptr;
    if (space) engine3->unload(*this);
    if (actors) sys().memory->free(actors);
    actors = nullptr;
    level = nullptr;
    capacity = 0;
    leaving = false;
  }
  // Tiles that change need memory of their own. Without it the layer stays as it was drawn.
  void prepare(Actor &a) {
    const Tiles *t = a.def->parts ? a.def->parts->tiles : nullptr;
    if (!t || (!t->changes && !t->moving_count)) return;
    const size_t size = size_t(t->map.cols) * t->map.rows;
    if (t->changes && !a.cells && (a.cells = static_cast<uint8_t *>(sys().memory->alloc(size, 1)))) memcpy(a.cells, t->map.map, size);
    if (t->moving_count && !a.art) a.art = static_cast<uint8_t *>(sys().memory->alloc(size, 1));
    if (a.art) redraw(a);
  }
  void activate() {
    if (named) for (unsigned i=0; i<capacity; ++i)
      if (actors[i].def) actors[i].away = !met(actors[i]);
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
        cue(a, Event::Start);
        if (a.def->script && a.def->script->create) a.def->script->create(*this, a);
      }
    }
  }
  bool load(unsigned index, int32_t transfer, int entry = -1) {
    if (index >= count) return false;
    unload();
    save();
    pending = -1;
    carry = transfer;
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
    if (entry >= 0 && entry < level->count && level->objects[entry].parts) {
      const int who = level->objects[entry].parts->arrives;
      if (who >= 0) {
        Actor &a = actors[who];
        a.x = a.last_x = actors[entry].x;
        a.y = a.last_y = actors[entry].y;
        if (a.place && actors[entry].place) *a.place = *actors[entry].place;
        a.state = transfer;
      }
    }
    activate();
    look(true);
    return true;
  }
  void meet(Actor &a, Actor &b) {
    const Parts *p = a.def->parts;
    if (p && p->touches && !b.tagged(p->touches)) return;
    a.touching = true;
    if (!a.touched) cue(a, Event::Touch);
    if (a.def->script && a.def->script->contact) a.def->script->contact(*this, a, b);
    if (p && p->life && p->life->touch) remove(a);
  }
  void leaveBy(Actor &a, uint16_t pressed) {
    const Exit &e = *a.def->parts->exit;
    const Actor *who = at(e.who);
    if (!who || (e.button && !(pressed & e.button))) return;
    if (a.place) {
      if (space && engine3->meets(*this, a, *who)) enter(e.target, e.entry, who->state);
    } else if (a.x < who->x + who->width && who->x < a.x + a.width && a.y < who->y + who->height && who->y < a.y + a.height)
      enter(e.target, e.entry, who->state);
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
    const Parts *p = a.def->parts;
    const Layer *layer = p ? p->layer : nullptr;
    const bool fixed = a.onScreen();
    const int cx = fixed ? 0 : layer ? camera_x * layer->move_x / 100 : camera_x;
    const int cy = fixed ? 0 : layer ? camera_y * layer->move_y / 100 : camera_y;
    arc::camera(cx, cy);
    const int sx = a.x - cx, sy = a.y - cy;
    if (p && p->tiles) {
      const ArcSprite *tiles = mono ? p->tiles->mono : p->tiles->color;
      ArcTilemap map = p->tiles->map;
      map.map = a.art ? a.art : cellsOf(a);
      if (!a.image) a.image = arc::image(*tiles);
      if (a.image > 0) over(layer, sx, sy, map.cols * map.tile_w, map.rows * map.tile_h,
                            [&](int x, int y) { arc::tilemap(a.image, map, x + cx, y + cy); });
    }
    if (p && p->shape) over(layer, sx, sy, p->shape->width, p->shape->height, [&](int x, int y) { figure(*p->shape, x, y); });
    const bool focused = p && p->button && focus == &a - actors;
    if (p && p->button && a.width) {
      const uint32_t color = p->label ? p->label->color : 7;
      if (focused) arc::fillRect(sx, sy, a.width, a.height, color);
      else arc::rect(sx, sy, a.width, a.height, color);
    }
    const Clip *clip = p && a.clip >= 0 ? p->clips + a.clip : nullptr;
    const ArcSprite *image = clip ? (mono ? clip->mono : clip->color) : mono ? a.def->mono : a.def->color;
    if (image) {
      // Clips of one object may use several sheets; the engine returns the same handle for the same one.
      const int32_t handle = clip ? arc::image(*image) : a.image ? a.image : arc::image(*image);
      a.image = handle;
      const unsigned frame = clip ? clip->frames[a.step] : a.frame;
      if (handle > 0) over(layer, sx, sy, image->w, image->h, [&](int x, int y) {
        draw(handle, frame, x + cx, y + cy, a.flip ? ARC_FLIP_X : 0);
      });
    }
    if (p && p->label) {
      const Label &l = *p->label;
      int x = sx, y = sy;
      if (a.width) {
        x += l.align == ARC_ALIGN_CENTER ? a.width / 2 : l.align == ARC_ALIGN_RIGHT ? a.width - 3 : 3;
        y += (a.height - 7) / 2;
      }
      write(a, x, y, focused && a.width ? 0 : l.color);
    }
    if (a.def->script && a.def->script->draw) a.def->script->draw(*this, a);
  }
  // Everything on the screen, from the lowest order to the highest.
  void picture() {
    clear(mono ? level->background_mono : level->background);
    int order = INT16_MIN;
    bool deep = space;  // 3D is drawn over what has a lower order than 0
    for (bool more = true; more; ) {
      if (deep && order >= 0) { arc::camera(0, 0); engine3->draw(*this); deep = false; }
      int next = INT16_MAX + 1;
      auto now = [&](int its) {
        if (its > order && its < next) next = its;
        return its == order;
      };
      for (unsigned i=0; i<capacity; ++i) {
        Actor &a = actors[i];
        if (!a.alive() || !a.visible || a.place) continue;
        if (now(a.def->parts && a.def->parts->layer ? a.def->parts->layer->order : 0)) paint(a);
      }
      for (unsigned i=0; particles && i<kParticles; ++i) {
        const Particle &p = particles[i];
        if (p.left && now(p.order))
          arc::fillRect(p.x / 256 - (p.fixed ? 0 : camera_x), p.y / 256 - (p.fixed ? 0 : camera_y), p.size, p.size, p.color);
      }
      more = next <= INT16_MAX;
      order = next;
    }
    arc::camera(0, 0);
    if (deep) engine3->draw(*this);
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
      if (a.alive() && a.def->script && a.def->script->update) a.def->script->update(*this, a);
    }
    travel();
    for (unsigned i=0; i<capacity; ++i) {
      actors[i].touched = actors[i].touching;
      actors[i].touching = false;
    }
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (!a.alive() || !a.width || !a.height || a.onScreen()) continue;
      for (unsigned j=i+1; j<capacity && a.alive(); ++j) {
        Actor &b = actors[j];
        if (!b.alive() || !b.width || !b.height || b.onScreen()) continue;
        if (int64_t(a.x)+a.width <= b.x || int64_t(b.x)+b.width <= a.x ||
            int64_t(a.y)+a.height <= b.y || int64_t(b.y)+b.height <= a.y) continue;
        meet(a, b);
        if (a.alive() && b.alive()) meet(b, a);
      }
    }
    if (space) engine3->step(*this);
    for (unsigned i=0; i<level->count; ++i)
      if (actors[i].alive() && actors[i].def->parts && actors[i].def->parts->exit) leaveBy(actors[i], pressed);
    look();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].alive()) grow(actors[i]);
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].alive()) advance(actors[i]);
    fly();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].art && turns(actors[i])) redraw(actors[i]);
    picture();
    endFrame();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].removed) destroy(actors[i]);
    for (unsigned i=0; i<level->buttons && pending<0; ++i) {
      const auto &r = level->routes[i];
      if (pressed & r.button) enter(r.target, -1, 0);
    }
  }
};
} // namespace arc::scene

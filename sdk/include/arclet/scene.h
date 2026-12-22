// Scenes made in Arclet Studio: objects from generated tables, scripts, tile
// layers, animation, sounds and screens. See sdk/docs/en/scenes.md.
#pragma once
#include <arclet/arclet.h>
#include <string.h>

namespace arc::scene {
struct World;
struct Actor;
using Hook = void (*)(World &, Actor &);
struct Behaviour {
  Hook create = nullptr;
  Hook update = nullptr;
  void (*contact)(World &, Actor &, Actor &) = nullptr;
  Hook draw = nullptr;
  Hook destroy = nullptr;
  Hook press = nullptr;  // A on the focused Button of this object
};

// ---- What the author sets. The scene compiler writes these tables.

enum class Kind : uint8_t { Int, Bool, Object, Sprite, Sound, Music, Scene };
struct Field { const char *name; int32_t value; Kind kind; const void *data = nullptr, *mono = nullptr; };
// A layer of tiles. solid has one bit per tile number.
struct Tiles { const ArcSprite *color, *mono; ArcTilemap map; const uint8_t *solid; };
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
};

// ---- The running scene

enum Side : uint8_t { HitLeft = 1, HitRight = 2, HitTop = 4, HitBottom = 8 };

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
  // False once it is removed.
  bool alive() const { return def && active && !removed; }
  bool onScreen() const { return def->anchor != InWorld; }
  // Whether the object has this script: other.is(game_scripts::Coin).
  bool is(const Behaviour &script) const { return def && def->script == &script; }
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
    return a;
  }
  // A copy of an object of this scene, while runtime/spare has room.
  Actor *spawn(const char *id, int32_t x, int32_t y) {
    if (leaving) return nullptr;
    for (unsigned i=0; i<level->count; ++i) {
      if (strcmp(level->objects[i].id, id)) continue;
      for (unsigned j=level->count; j<capacity; ++j) {
        if (actors[j].def) continue;
        actors[j] = fresh(level->objects+i, x, y);
        return actors+j;
      }
    }
    return nullptr;
  }
  // Takes the object out of the scene after this frame.
  void remove(Actor &a) {
    if (!a.removed) cue(a, Event::Remove);
    a.removed = true;
  }

  // ---- Solid tiles and boxes

  bool solidTile(const Actor &layer, int x, int y, int w, int h) const {
    const Tiles &t = *layer.def->parts->tiles;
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
        const uint8_t tile = t.map.map[r * t.map.cols + c];
        if (tile != ARC_NO_COLOR && (t.solid[tile >> 3] >> (tile & 7) & 1)) return true;
      }
    return false;
  }
  // Would `a` touch something solid at x, y? The sides of the level are walls,
  // its top and bottom are open.
  bool blocked(const Actor &a, int x, int y) const {
    if (level->width && (x < 0 || x + a.width > level->width)) return true;
    for (unsigned i=0; i<capacity; ++i) {
      const Actor &b = actors[i];
      if (&b == &a || !b.def || b.removed || !b.def->parts || b.onScreen()) continue;
      if (b.def->parts->tiles && solidTile(b, x, y, a.width, a.height)) return true;
      if (b.def->parts->solid && x < b.x + b.width && b.x < x + a.width &&
          y < b.y + b.height && b.y < y + a.height) return true;
    }
    return false;
  }
  // Stands on something solid.
  bool grounded(const Actor &a) const { return blocked(a, a.x, a.y + 1); }
  // Moves up to the first obstacle, X first. Returns the sides that were hit.
  uint8_t move(Actor &a, int dx, int dy) {
    uint8_t hit = 0;
    for (int s = dx < 0 ? -1 : 1; dx; dx -= s) {
      if (blocked(a, a.x + s, a.y)) { hit |= s < 0 ? HitLeft : HitRight; break; }
      a.x += s;
    }
    for (int s = dy < 0 ? -1 : 1; dy; dy -= s) {
      if (blocked(a, a.x, a.y + s)) { hit |= s < 0 ? HitTop : HitBottom; break; }
      a.y += s;
    }
    return hit;
  }

  // ---- Animation and sounds

  void cue(const Actor &a, Event event) {
    if (!a.def->parts) return;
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
      if (s[0] == '{' && s[1] == '}') {
        s += 2;
        const Actor *who = l.value >= 0 && l.value < level->count ? actors + l.value : nullptr;
        int32_t value = who ? who->state : 0;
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
  void look() {
    const Actor *who = at(level->camera);
    if (!who) return;
    const int w = arc::width(), h = arc::height();
    int x = who->x + who->width / 2 - w / 2, y = who->y + who->height / 2 - h / 2;
    if (level->width) {
      x = level->width <= w ? (level->width - w) / 2 : x < 0 ? 0 : x > level->width - w ? level->width - w : x;
      // A level lower than the screen stands on its bottom edge.
      y = level->height <= h ? level->height - h : y < 0 ? 0 : y > level->height - h ? level->height - h : y;
    }
    camera_x = x; camera_y = y;
  }

  // ---- Life of a scene

  void destroy(Actor &a) {
    if (a.created && a.def && a.def->script && a.def->script->destroy)
      a.def->script->destroy(*this, a);
    const int32_t image = a.image;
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
    if (actors) sys().memory->free(actors);
    actors = nullptr;
    level = nullptr;
    capacity = 0;
    leaving = false;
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
        cue(a, Event::Start);
        if (a.def->script && a.def->script->create) a.def->script->create(*this, a);
      }
    }
  }
  bool load(unsigned index, int32_t transfer, int entry = -1) {
    if (index >= count) return false;
    unload();
    pending = -1;
    carry = transfer;
    elapsed = 0;
    focus = -1;
    camera_x = camera_y = 0;
    clock = 0;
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
      dice = sys().core->random32() | 1u;
    }
    for (unsigned i=0; i<level->count; ++i) {
      auto &d = level->objects[i];
      int x = d.x, y = d.y;
      if (d.anchor != InWorld) anchor(d.anchor, x, y);
      actors[i] = fresh(&d, x, y);
    }
    if (entry >= 0 && entry < level->count && level->objects[entry].parts) {
      const int who = level->objects[entry].parts->arrives;
      if (who >= 0) {
        Actor &a = actors[who];
        a.x = a.last_x = actors[entry].x;
        a.y = a.last_y = actors[entry].y;
        a.state = transfer;
      }
    }
    activate();
    look();
    return true;
  }
  void meet(Actor &a, Actor &b) {
    a.touching = true;
    if (!a.touched) cue(a, Event::Touch);
    if (a.def->script && a.def->script->contact) a.def->script->contact(*this, a, b);
  }
  void leaveBy(Actor &a, uint16_t pressed) {
    const Exit &e = *a.def->parts->exit;
    const Actor *who = at(e.who);
    if (!who || (e.button && !(pressed & e.button))) return;
    if (a.x < who->x + who->width && who->x < a.x + a.width && a.y < who->y + who->height && who->y < a.y + a.height)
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
      const ArcTilemap &map = p->tiles->map;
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
    for (bool more = true; more; ) {
      int next = INT16_MAX + 1;
      auto now = [&](int its) {
        if (its > order && its < next) next = its;
        return its == order;
      };
      for (unsigned i=0; i<capacity; ++i) {
        Actor &a = actors[i];
        if (!a.alive() || !a.visible) continue;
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
    for (unsigned i=0; i<level->count; ++i)
      if (actors[i].alive() && actors[i].def->parts && actors[i].def->parts->exit) leaveBy(actors[i], pressed);
    look();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].alive()) advance(actors[i]);
    fly();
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

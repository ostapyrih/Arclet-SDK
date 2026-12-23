// 3D of scenes made in Arclet Studio: models, a camera, a light, shadows and boxes
// that touch. A game without 3D objects does not have this code.
// See sdk/docs/en/scenes.md.
#pragma once
#include <arclet/r3d.h>
#include <arclet/scene.h>

namespace arc::scene {
// ---- What the author sets. The scene compiler writes these tables.

struct Box3 {
  uint16_t width, height, depth;
  int16_t x, y, z;  // its middle, from the place of the object
  bool solid;
};
struct Space {
  Place at;
  const r3d::Model *model;
  const Box3 *box;
  int16_t spin[3];  // yaw, pitch, roll: degrees in a second
  bool shadow;      // the model casts one
};
enum class Shade3 : uint8_t { None, Map, Floor };
struct Depth {
  const r3d::Model *const *models;       // everything this scene can show
  const r3d::Texture *const *textures;
  uint16_t model_count, texture_count;
  int16_t camera, follow;  // objects, or -1
  uint16_t smooth;         // ms the camera takes to come near the object it follows
  bool turn;               // it also turns with that object
  int16_t horizon;
  ArcLight3 light;
  Shade3 shade;
  uint8_t strength;
  int16_t floor;           // where a Floor shadow lies
  uint16_t clear;          // behind what is translucent
};

// ---- The running scene

struct Space3 {
  Place *places;
  int32_t *textures, *meshes;
  r3d::Material *materials;
  Place eye, start, target;  // the camera now, and it and what it follows at the start
};

// A turn by whole degrees, as the 3D driver does it: roll, then pitch, then yaw.
struct Turn3 {
  int m[9];  // right, up, forward; 256 = 1
  explicit Turn3(int yaw, int pitch = 0, int roll = 0) {
    const int sy = World::sine(yaw), cy = World::sine(yaw + 90), sp = World::sine(pitch), cp = World::sine(pitch + 90);
    const int sr = World::sine(roll), cr = World::sine(roll + 90), k = 256;
    const int f[3] = {sy * cp / k, sp, cy * cp / k}, r[3] = {cy, 0, -sy};
    const int u[3] = {-sy * sp / k, cp, -cy * sp / k};
    for (int i=0; i<3; ++i) {
      m[i] = (r[i] * cr + u[i] * sr) / k;
      m[3 + i] = (u[i] * cr - r[i] * sr) / k;
      m[6 + i] = f[i];
    }
  }
  void apply(int32_t &x, int32_t &y, int32_t &z) const {
    const int64_t a = x, b = y, c = z;
    x = int32_t((a * m[0] + b * m[3] + c * m[6]) / 256);
    y = int32_t((a * m[1] + b * m[4] + c * m[7]) / 256);
    z = int32_t((a * m[2] + b * m[5] + c * m[8]) / 256);
  }
};

namespace space3 {
struct Bounds { int32_t low[3], high[3]; };

inline const Space *of(const Actor &a) { return a.def && a.def->parts ? a.def->parts->space : nullptr; }

// The Box3D of an object. It stays along the axes; a quarter turn swaps its width and depth.
inline bool bounds(const Actor &a, Bounds &b) {
  const Space *s = of(a);
  if (!a.place || !s || !s->box) return false;
  const Box3 &box = *s->box;
  int32_t size[3] = {box.width, box.height, box.depth}, middle[3] = {box.x, box.y, box.z};
  Turn3(a.place->yaw).apply(middle[0], middle[1], middle[2]);
  if (a.place->yaw % 180 == 90 || a.place->yaw % 180 == -90) { size[0] = box.depth; size[2] = box.width; }
  const int32_t at[3] = {a.place->x, a.place->y, a.place->z};
  for (int i=0; i<3; ++i) {
    b.low[i] = at[i] + middle[i] - size[i] / 2;
    b.high[i] = b.low[i] + size[i];
  }
  return true;
}
inline bool overlap(const Bounds &a, const Bounds &b) {
  for (int i=0; i<3; ++i)
    if (a.high[i] <= b.low[i] || b.high[i] <= a.low[i]) return false;
  return true;
}
inline bool meets(const World &, const Actor &a, const Actor &b) {
  Bounds x, y;
  return bounds(a, x) && bounds(b, y) && overlap(x, y);
}
inline int16_t round(int32_t degrees) { return int16_t(degrees % 360); }
inline int16_t fit(int32_t v) { return int16_t(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }
inline r3d::Pose pose(const Place &p) {
  return {{fit(p.x), fit(p.y), fit(p.z)}, p.yaw, p.pitch, p.roll};
}

inline void enter(World &w, Actor &a) {
  const Space *s = of(a);
  if (!s || !w.space) return;
  a.place = w.space->places + (&a - w.actors);
  *a.place = s->at;
}

// Where the camera goes: as far from the object it follows as at the start.
inline Place aim(const World &w) {
  const Depth &d = *w.level->depth;
  const Space3 &s = *w.space;
  auto alive = [&](int slot) { return slot >= 0 && w.actors[slot].alive() && w.actors[slot].place ? w.actors[slot].place : nullptr; };
  const Place *own = alive(d.camera), *who = alive(d.follow);
  if (!who) return d.follow >= 0 || !own ? s.eye : *own;
  Place to = s.start;
  int32_t x = to.x - s.target.x, y = to.y - s.target.y, z = to.z - s.target.z;
  if (d.turn) {
    const int by = who->yaw - s.target.yaw;
    Turn3(by).apply(x, y, z);
    to.yaw = round(to.yaw + by);
  }
  to.x = who->x + x; to.y = who->y + y; to.z = who->z + z;
  return to;
}

inline void unload(World &w) {
  Space3 *s = w.space;
  const Depth &d = *w.level->depth;
  if (r3d::available()) {
    for (unsigned i=0; s->meshes && i<d.model_count; ++i) if (s->meshes[i] > 0) r3d::release(s->meshes[i]);
    for (unsigned i=0; s->textures && i<d.texture_count; ++i) if (s->textures[i] > 0) r3d::release(s->textures[i]);
  }
  void *rooms[] = {s->places, s->textures, s->meshes, s->materials, s};
  for (void *p : rooms) if (p) sys().memory->free(p);
  w.space = nullptr;
}

inline bool load(World &w) {
  const Depth &d = *w.level->depth;
  auto room = [](size_t size) {
    void *p = size ? sys().memory->alloc(size, 0) : nullptr;
    if (p) memset(p, 0, size);
    return p;
  };
  unsigned paints = 0;
  for (unsigned i=0; i<d.model_count; ++i) paints += d.models[i]->material_count;
  auto *s = static_cast<Space3 *>(room(sizeof(Space3)));
  if (!s) return false;
  w.space = s;
  s->places = static_cast<Place *>(room(sizeof(Place) * w.capacity));
  s->textures = static_cast<int32_t *>(room(sizeof(int32_t) * d.texture_count));
  s->meshes = static_cast<int32_t *>(room(sizeof(int32_t) * d.model_count));
  s->materials = static_cast<r3d::Material *>(room(sizeof(r3d::Material) * paints));
  if ((w.capacity && !s->places) || (d.texture_count && !s->textures) || (d.model_count && !s->meshes) ||
      (paints && !s->materials)) {
    sys().core->log("scene: not enough memory for the 3D");
    return false;
  }
  for (unsigned i=0; i<w.capacity; ++i) if (w.actors[i].def) enter(w, w.actors[i]);
  const Place *eye = d.camera >= 0 ? w.actors[d.camera].place : nullptr;
  const Place *who = d.follow >= 0 ? w.actors[d.follow].place : nullptr;
  if (eye) s->eye = s->start = *eye;
  if (who) s->target = *who;
  if (!r3d::available()) return true;
  for (unsigned i=0; i<d.texture_count; ++i)
    if ((s->textures[i] = r3d::texture(*d.textures[i])) < 0) { sys().core->log("scene: too many textures"); return false; }
  r3d::Material *paint = s->materials;
  for (unsigned i=0; i<d.model_count; ++i) {
    s->meshes[i] = r3d::load(*d.models[i], paint, [&](const r3d::Texture *t) -> int32_t {
      for (unsigned j=0; j<d.texture_count; ++j) if (d.textures[j] == t) return s->textures[j];
      return 0;
    });
    if (s->meshes[i] < 0) { sys().core->log("scene: too many models"); return false; }
    paint += d.models[i]->material_count;
  }
  return true;
}

inline void step(World &w) {
  const int ms = w.elapsed < 100 ? int(w.elapsed) : 100;
  for (unsigned i=0; i<w.capacity; ++i) {
    Actor &a = w.actors[i];
    const Space *s = of(a);
    if (!a.alive() || !a.place || !s) continue;
    int16_t *angle[3] = {&a.place->yaw, &a.place->pitch, &a.place->roll};
    for (int k=0; k<3; ++k) {
      if (!s->spin[k]) continue;
      const int32_t way = a.place->part[k] + s->spin[k] * ms;
      *angle[k] = round(*angle[k] + way / 1000);
      a.place->part[k] = int16_t(way % 1000);
    }
  }
  for (unsigned i=0; i<w.capacity; ++i) {
    Actor &a = w.actors[i];
    if (!a.alive() || !a.place) continue;
    for (unsigned j=i+1; j<w.capacity && a.alive(); ++j) {
      Actor &b = w.actors[j];
      if (!b.alive() || !b.place || !meets(w, a, b)) continue;
      w.meet(a, b);
      if (a.alive() && b.alive()) w.meet(b, a);
    }
  }
  const Place to = aim(w);
  Place &eye = w.space->eye;
  const int smooth = w.level->depth->smooth;
  if (!smooth || !ms) { eye = to; return; }
  auto glide = [&](int32_t &from, int32_t end) {
    const int32_t way = end - from, part = way * ms / (smooth + ms);
    from += part ? part : way > 0 ? 1 : way < 0 ? -1 : 0;
  };
  glide(eye.x, to.x); glide(eye.y, to.y); glide(eye.z, to.z);
  const int32_t about = ((to.yaw - eye.yaw) % 360 + 540) % 360 - 180;
  int32_t yaw = 0;
  glide(yaw, about);
  eye.yaw = round(eye.yaw + yaw);
  eye.pitch = to.pitch; eye.roll = to.roll;
}

inline void draw(World &w) {
  if (!r3d::available()) return;
  const Depth &d = *w.level->depth;
  Space3 &s = *w.space;
  r3d::View view;
  view.camera = pose(s.eye);
  if (w.shaking) {
    view.camera.position.x = fit(view.camera.position.x + w.random(2 * w.shake_size + 1) - w.shake_size);
    view.camera.position.y = fit(view.camera.position.y + w.random(2 * w.shake_size + 1) - w.shake_size);
  }
  view.light = d.light;
  view.clear = d.clear;
  view.horizon = d.horizon;
  view.flags = ARC_VIEW3_SEE_THROUGH;
  if (!r3d::begin(view)) return;
  for (unsigned i=0; i<w.capacity; ++i) {
    Actor &a = w.actors[i];
    const Space *space = of(a);
    if (!a.alive() || !a.visible || !a.place || !space) continue;
    for (unsigned j=0; space->model && j<d.model_count; ++j) {
      if (d.models[j] != space->model) continue;
      r3d::Draw one;
      one.pose = pose(*a.place);
      one.tag = i + 1;
      one.flags = space->shadow ? 0 : ARC_DRAW3_NO_SHADOW;
      r3d::draw(s.meshes[j], one);
      break;
    }
    if (a.def->script && a.def->script->draw) a.def->script->draw(w, a);  // may draw more in 3D
  }
  if (d.shade != Shade3::None) {
    // Around what the camera follows, or in front of it.
    const Actor *who = d.follow >= 0 && w.actors[d.follow].place ? w.actors + d.follow : nullptr;
    int32_t x = 0, y = 0, z = 128;
    Turn3(s.eye.yaw, s.eye.pitch).apply(x, y, z);
    x = who ? who->place->x : s.eye.x + x; y = who ? who->place->y : s.eye.y + y; z = who ? who->place->z : s.eye.z + z;
    r3d::Shadow shadow;
    shadow.kind = d.shade == Shade3::Map ? ARC_SHADOW3_MAP : ARC_SHADOW3_PLANE;
    shadow.strength = d.strength;
    shadow.center = {fit(x), fit(y), fit(z)};
    shadow.plane_y = d.floor;
    shadow.min_x = fit(x - 1024); shadow.max_x = fit(x + 1024);
    shadow.min_z = fit(z - 1024); shadow.max_z = fit(z + 1024);
    r3d::shadow(shadow);
  }
  r3d::end();
}
inline constexpr Engine3 engine{load, unload, enter, step, draw, meets};
}  // namespace space3

// ---- For scripts

// Moves an object in 3D up to the first solid Box3D: X, then Y, then Z. Returns the sides that
// were hit: HitLeft, HitRight, HitTop (above), HitBottom (it stands), HitFront, HitBack.
inline uint8_t move(World &w, Actor &a, int dx, int dy, int dz) {
  if (!a.place) return 0;
  constexpr uint8_t sides[3][2] = {{HitLeft, HitRight}, {HitBottom, HitTop}, {HitBack, HitFront}};
  int32_t way[3] = {dx, dy, dz}, *at[3] = {&a.place->x, &a.place->y, &a.place->z};
  uint8_t hit = 0;
  for (int k=0; k<3; ++k) {
    if (!way[k]) continue;
    space3::Bounds own, other;
    int32_t left = way[k];
    if (space3::bounds(a, own))
      for (unsigned i=0; i<w.capacity; ++i) {
        const Actor &b = w.actors[i];
        const Space *s = space3::of(b);
        if (&b == &a || !b.alive() || !s || !s->box || !s->box->solid || !space3::bounds(b, other)) continue;
        const int p = (k + 1) % 3, q = (k + 2) % 3;
        if (own.high[p] <= other.low[p] || other.high[p] <= own.low[p] ||
            own.high[q] <= other.low[q] || other.high[q] <= own.low[q]) continue;
        // Inside it already: out is always free.
        const int32_t gap = left > 0 ? other.low[k] - own.high[k] : other.high[k] - own.low[k];
        if (left > 0 ? gap >= 0 && gap < left : gap <= 0 && gap > left) { left = gap; hit |= sides[k][way[k] > 0]; }
      }
    *at[k] += left;
  }
  a.hit = hit;
  return hit;
}
// Stands on something solid.
inline bool grounded(World &w, Actor &a) {
  if (!a.place) return false;
  const Place kept = *a.place;
  const uint8_t before = a.hit;
  const bool stands = move(w, a, 0, -1, 0) & HitBottom;
  *a.place = kept;
  a.hit = before;
  return stands;
}
// Goes along where the object looks: units in a second, `ahead` forward and `aside` to its right.
inline uint8_t walk(World &w, Actor &a, int ahead, int aside = 0) {
  if (!a.place) return 0;
  const int ms = w.elapsed < 50 ? int(w.elapsed) : 50;
  int32_t x = aside * ms, y = 0, z = ahead * ms;
  Turn3(a.place->yaw).apply(x, y, z);
  a.part_x += x; a.part_y += z;
  const int dx = a.part_x / 1000, dz = a.part_y / 1000;
  a.part_x -= dx * 1000; a.part_y -= dz * 1000;
  return move(w, a, dx, 0, dz);
}
// Falls: vy is its speed up, units in a second. To jump set vy when it is grounded.
inline uint8_t fall(World &w, Actor &a, int gravity) {
  const int ms = w.elapsed < 50 ? int(w.elapsed) : 50;
  if (a.vy <= 0 && grounded(w, a)) {
    a.vy = a.pull = 0;
    return a.hit = HitBottom;
  }
  a.vy -= gravity * ms / 1000;
  a.pull += a.vy * ms;
  const int dy = a.pull / 1000;
  a.pull -= dy * 1000;
  const uint8_t hit = move(w, a, 0, dy, 0);
  if (hit & (HitTop | HitBottom)) a.vy = a.pull = 0;
  return hit;
}
// Turns to the right by degrees in a second.
inline void turn(World &w, Actor &a, int speed) {
  if (!a.place) return;
  const int way = a.place->part[0] + speed * int(w.elapsed < 50 ? w.elapsed : 50);
  a.place->yaw = space3::round(a.place->yaw + way / 1000);
  a.place->part[0] = int16_t(way % 1000);
}
// Units between two objects in 3D.
inline int distance3(const Actor &a, const Actor &b) {
  if (!a.place || !b.place) return 0;
  const int64_t x = a.place->x - b.place->x, y = a.place->y - b.place->y, z = a.place->z - b.place->z;
  uint64_t square = uint64_t(x * x + y * y + z * z), root = 0;
  for (uint64_t bit = 1u << 30; bit; bit >>= 1)
    if ((root + bit) * (root + bit) <= square) root += bit;
  return int(root);
}
// The object whose model is at a point of the last picture, or null.
inline Actor *under(World &w, int x, int y) {
  const uint32_t tag = w.space && r3d::available() ? r3d::pick(x, y) : 0;
  return tag && tag <= w.capacity && w.actors[tag - 1].alive() ? w.actors + tag - 1 : nullptr;
}
}  // namespace arc::scene

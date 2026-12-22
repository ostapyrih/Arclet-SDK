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
};
enum class Kind : uint8_t { Int, Bool, Object };
struct Field { const char *name; int32_t value; Kind kind; };
struct Definition {
  const char *id;
  const Behaviour *script;
  const Field *fields;
  const ArcSprite *color, *mono;
  int16_t x, y;
  uint16_t count;
  bool visible;
};
struct Route { uint16_t button, target; };
struct Level {
  const char *id;
  const Definition *objects;
  const Route *routes;
  uint16_t count, buttons;
};

struct Actor {
  const Definition *def;
  int32_t x, y;
  uint16_t width, height; // nonzero dimensions enable contact
  int32_t state, image;
  bool active, removed, created;
  bool visible; // false: neither the sprite nor the draw hook runs
  const Field *field(const char *name, Kind kind) const {
    for (unsigned i=0; i<def->count; ++i) {
      const auto &f = def->fields[i];
      if (f.kind == kind && !strcmp(name, f.name)) return &f;
    }
    return nullptr;
  }
  int32_t integer(const char *name) const {
    auto f = field(name, Kind::Int);
    return f ? f->value : 0;
  }
  bool boolean(const char *name) const {
    auto f = field(name, Kind::Bool);
    return f && f->value;
  }
  bool alive() const { return def && active && !removed; }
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
  bool leaving = false;

  // References always address the original authored slot, never a later clone.
  Actor *reference(const Actor &owner, const char *name) {
    auto f = owner.field(name, Kind::Object);
    if (!f || f->value < 0 || f->value >= level->count) return nullptr;
    auto &a = actors[f->value];
    return a.alive() ? &a : nullptr;
  }
  bool go(const char *id, int32_t transfer = 0) {
    if (leaving || pending >= 0) return false;
    for (unsigned i=0; i<count; ++i) {
      if (!strcmp(levels[i].id, id)) {
        pending = i;
        nextCarry = transfer;
        return true;
      }
    }
    return false;
  }
  Actor *spawn(const char *id, int32_t x, int32_t y) {
    if (leaving) return nullptr;
    for (unsigned i=0; i<level->count; ++i) {
      if (strcmp(level->objects[i].id, id)) continue;
      for (unsigned j=level->count; j<capacity; ++j) {
        if (actors[j].def) continue;
        actors[j] = Actor{level->objects+i, x, y, 0, 0, 0, 0, false, false, false, level->objects[i].visible};
        return actors+j;
      }
    }
    return nullptr;
  }
  void remove(Actor &a) { a.removed = true; }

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
    for (unsigned i=capacity; i>0; --i) destroy(actors[i-1]);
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
        if (a.def->script && a.def->script->create) a.def->script->create(*this, a);
      }
    }
  }
  bool load(unsigned index, int32_t transfer) {
    if (index >= count) return false;
    unload();
    pending = -1;
    carry = transfer;
    elapsed = 0;
    level = levels + index;
    capacity = unsigned(level->count) + spare;
    if (capacity) {
      actors = static_cast<Actor *>(sys().memory->alloc(sizeof(Actor)*capacity, 0));
      if (!actors) { capacity = 0; level = nullptr; return false; }
      for (unsigned i=0; i<capacity; ++i) actors[i] = {};
    }
    for (unsigned i=0; i<level->count; ++i) {
      auto &d = level->objects[i];
      actors[i] = Actor{&d, d.x, d.y, 0, 0, 0, 0, false, false, false, d.visible};
    }
    activate();
    return true;
  }
  void frame(uint32_t dt, uint16_t pressed, bool mono) {
    elapsed = dt;
    activate();
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (a.alive() && a.def->script && a.def->script->update) a.def->script->update(*this, a);
    }
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (!a.alive() || !a.width || !a.height) continue;
      for (unsigned j=i+1; j<capacity && a.alive(); ++j) {
        Actor &b = actors[j];
        if (!b.alive() || !b.width || !b.height) continue;
        if (int64_t(a.x)+a.width <= b.x || int64_t(b.x)+b.width <= a.x ||
            int64_t(a.y)+a.height <= b.y || int64_t(b.y)+b.height <= a.y) continue;
        if (a.def->script && a.def->script->contact) a.def->script->contact(*this, a, b);
        if (a.alive() && b.alive() && b.def->script && b.def->script->contact)
          b.def->script->contact(*this, b, a);
      }
    }
    clear(0);
    for (unsigned i=0; i<capacity; ++i) {
      Actor &a = actors[i];
      if (!a.alive() || !a.visible) continue;
      const ArcSprite *image = mono ? a.def->mono : a.def->color;
      if (image && !a.image) a.image = arc::image(*image);
      if (a.image > 0) draw(a.image, 0, a.x, a.y);
      if (a.def->script && a.def->script->draw) a.def->script->draw(*this, a);
    }
    endFrame();
    for (unsigned i=0; i<capacity; ++i)
      if (actors[i].removed) destroy(actors[i]);
    for (unsigned i=0; i<level->buttons && pending<0; ++i) {
      const auto &r = level->routes[i];
      if (pressed & r.button) go(levels[r.target].id);
    }
  }
};
} // namespace arc::scene

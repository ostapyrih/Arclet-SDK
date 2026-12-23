// What the simulator of Arclet Studio shows of a running scene, and the values
// changed there. Not part of a game for a console.
#pragma once
#include <arclet/scene.h>
#include <stdio.h>
#include <string.h>

// Defined by the simulator.
extern "C" {
// True when a new state is wanted now.
int arclet_sim_scene_wanted(void);
void arclet_sim_scene(const char *json, unsigned size);
// The next change made in Studio: 0 when there is none.
int arclet_sim_scene_change(int *slot, char name[64], int32_t *value);
}

namespace arc::scene {
inline void change(World &w) {
  int slot;
  char name[64];
  int32_t value;
  while (arclet_sim_scene_change(&slot, name, &value)) {
    if (name[0] == '#') {
      for (unsigned i=0; i<w.named; ++i)
        if (!strcmp(name + 1, w.names[i].name)) w.numbers[i] = value;
      continue;
    }
    if (slot < 0 || unsigned(slot) >= w.capacity || !w.actors[slot].alive()) continue;
    Actor &a = w.actors[slot];
    if (a.place && name[0] == '@') {
      Place &p = *a.place;
      if (!strcmp(name, "@x")) { p.x = value; continue; }
      if (!strcmp(name, "@y")) { p.y = value; continue; }
      if (!strcmp(name, "@z")) { p.z = value; continue; }
      if (!strcmp(name, "@yaw")) { p.yaw = int16_t(value % 360); continue; }
      if (!strcmp(name, "@pitch")) { p.pitch = int16_t(value % 360); continue; }
      if (!strcmp(name, "@roll")) { p.roll = int16_t(value % 360); continue; }
    }
    if (!strcmp(name, "@x")) a.x = a.last_x = value;
    else if (!strcmp(name, "@y")) a.y = a.last_y = value;
    else if (!strcmp(name, "@state")) a.state = value;
    else if (!strcmp(name, "@visible")) a.visible = value;
    else a.set(name, value);
  }
}

inline void inspect(World &w) {
  if (!arclet_sim_scene_wanted()) return;
  static char text[1 << 16];
  unsigned n = 0;
  auto add = [&](const char *format, auto... values) {
    if (n < sizeof text) n += unsigned(snprintf(text + n, sizeof text - n, format, values...));
  };
  add("{\"scene\":\"%s\",\"carry\":%d,\"camera\":[%d,%d],\"eye\":\"%s\",\"deep\":%s,\"numbers\":{", w.level->id, int(w.carry), w.camera_x, w.camera_y,
      w.camera >= 0 && w.actors[w.camera].def ? w.actors[w.camera].def->id : "", w.deep ? "true" : "false");
  for (unsigned i=0; i<w.named; ++i) add("%s\"%s\":%d", i ? "," : "", w.names[i].name, int(w.numbers[i]));
  add("%s", "},\"objects\":[");
  bool first = true;
  for (unsigned i=0; i<w.capacity && n < sizeof text - 4096; ++i) {
    const Actor &a = w.actors[i];
    if (!a.def || a.away) continue;
    add("%s{\"slot\":%u,\"id\":\"%s\",\"x\":%d,\"y\":%d,\"state\":%d,\"visible\":%s,\"copy\":%s", first ? "" : ",", i, a.def->id,
        int(a.place ? a.place->x : a.x), int(a.place ? a.place->y : a.y), int(a.state), a.visible ? "true" : "false", i >= w.level->count ? "true" : "false");
    first = false;
    if (a.place) add(",\"z\":%d,\"yaw\":%d,\"pitch\":%d,\"roll\":%d", int(a.place->z), a.place->yaw, a.place->pitch, a.place->roll);
    if (a.clip >= 0) add(",\"clip\":\"%s\",\"frame\":%u", a.parts->clips[a.clip].name, unsigned(a.step));
    if (a.def->count) {
      bool more = false;
      add("%s", ",\"values\":{");
      for (unsigned j=0, at=0; j<a.def->count; ++j) {
        for (unsigned k=0; k<a.def->scripts[j].count; ++k, ++at) {
          const Field &f = a.def->scripts[j].fields[k];
          // Two scripts may use one name: the first is shown, and it is the one set() changes.
          if ((f.kind != Kind::Int && f.kind != Kind::Bool) || a.field(f.name, f.kind) != &f) continue;
          const int32_t value = a.own ? a.own[at] : f.value;
          add("%s\"%s\":", more ? "," : "", f.name);
          if (f.kind == Kind::Bool) add("%s", value ? "true" : "false");
          else add("%d", int(value));
          more = true;
        }
      }
      add("%s", "}");
    }
    add("%s", "}");
  }
  add("%s", "]}");
  if (n < sizeof text) arclet_sim_scene(text, n);
}
} // namespace arc::scene

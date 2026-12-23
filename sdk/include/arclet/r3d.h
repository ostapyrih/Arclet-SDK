// 3D for native games: describe the scene, the console's render3d driver draws it.
// List "3d" under "uses" (or "requires") features in game.json, include this header,
// and check arc::r3d::available(). The C interface is engine/include/arclet/render3d.h.
#pragma once

#include <arclet/arclet.h>

namespace arc::r3d {

using Point = ArcPoint3;
using Pose = ArcPose3;
using Camera = ArcPose3;
using Vertex = ArcVertex3;
using Texture = ArcTexture3;
using Material = ArcMaterial3;
using Face = ArcFace3;
using Mesh = ArcMesh3;
using Light = ArcLight3;
using View = ArcView3;
using Draw = ArcDraw3;
using Shadow = ArcShadow3;

constexpr int width = ARC_R3D_WIDTH, height = ARC_R3D_HEIGHT;

// True when this console has a 3D driver loaded for the game.
inline bool available() { return sys().r3d != nullptr; }
inline ArcR3dInfo info() {
  ArcR3dInfo i{};
  if (sys().r3d) sys().r3d->info(&i);
  return i;
}
inline bool hasEffect(int effect) { return info().effects & (1u << effect); }

// A colour canvas with an RGB332 palette (index 254 is white), which the 3D view
// and a HUD share. Returns false on a mono display or without memory.
bool canvas();
// The canvas() palette index closest to an RGB565 colour, for 2D drawing.
constexpr uint8_t color(uint16_t rgb565) {
  return uint8_t(((rgb565 >> 11) * 7 + 15) / 31 << 5 | (((rgb565 >> 5) & 63) * 7 + 31) / 63 << 2 |
                 ((rgb565 & 31) * 3 + 15) / 31);
}

// Handles: positive on success, ARC_GFX_E* (negative) on failure.
inline int32_t texture(const Texture &t) { return sys().r3d->texture(&t); }
inline int32_t mesh(const Mesh &m) { return sys().r3d->mesh(&m); }
// A model asset of assets.json: its materials name the textures they are painted with.
struct Model {
  const Vertex *vertices;
  const Face *faces;
  const Material *materials;
  const Texture *const *textures;  // one per material, or null
  uint16_t vertex_count, face_count, material_count;
};
// Registers a model. `room` holds model.material_count materials for as long as the mesh is
// used; `texture_of(const Texture *)` gives the handle of a texture registered before.
template <class Find> int32_t load(const Model &model, Material *room, Find texture_of) {
  for (unsigned i = 0; i < model.material_count; ++i) {
    room[i] = model.materials[i];
    room[i].texture = model.textures[i] ? texture_of(model.textures[i]) : 0;
    if (room[i].texture < 0) return room[i].texture;
  }
  Mesh m{};
  m.vertices = model.vertices, m.faces = model.faces, m.materials = room;
  m.vertex_count = model.vertex_count, m.face_count = model.face_count, m.material_count = model.material_count;
  return mesh(m);
}
inline void touch(int32_t handle) { sys().r3d->touch(handle); }
inline void release(int32_t handle) { sys().r3d->release(handle); }

// One frame: begin, draw, shadow, effect, end.
inline bool begin(const View &v) { return sys().r3d->begin(&v) == 0; }
inline bool draw(int32_t mesh, const Draw &d) { return sys().r3d->draw(mesh, &d) == 0; }
inline bool draw(int32_t mesh, const Pose &pose, uint32_t tag = 0) {
  Draw d;
  d.pose = pose;
  d.tag = tag;
  return draw(mesh, d);
}
// A triangle in camera space, outside any mesh.
inline bool face(const Vertex &a, const Vertex &b, const Vertex &c, const Material &m) {
  const Vertex v[3] = {a, b, c};
  return sys().r3d->face(v, &m) == 0;
}
inline bool triangle(Point a, Point b, Point c, uint16_t rgb565) {
  Material m;
  m.color = rgb565;
  Vertex va, vb, vc;
  va.position = a, vb.position = b, vc.position = c;
  return face(va, vb, vc, m);
}
inline bool shadow(const Shadow &s) { return sys().r3d->shadow(&s) == 0; }
inline bool effect(int effect, uint32_t strength) { return sys().r3d->effect(effect, strength) == 0; }
inline bool end(int x = 0, int y = 0) { return sys().r3d->end(x, y) == 0; }
inline uint32_t pick(int x, int y) { return sys().r3d->pick(x, y); }

// Animation helpers that run in the game (no driver needed).
struct Keyframe { uint16_t tick; Pose pose; };
enum class Playback : uint8_t { Once, Loop };
// Sorted keyframes, strictly increasing ticks starting at zero.
bool samplePose(const Keyframe *keys, uint16_t count, uint32_t tick, Playback playback, Pose &pose);

struct Bone {
  int16_t parent = -1;  // earlier bone index, or -1 for a root
  Pose bind{};          // parent-local bind transform, in mesh space
};
struct BoneWeights {
  uint8_t joints[4]{};   // ignored where weight is zero
  uint8_t weights[4]{};  // sum must be 255
};
struct SkinTransform {
  float localToMesh[12];  // scratch, one entry per bone
  float inBind[12];
};
struct Skeleton {
  const Bone *bones;
  uint8_t count;  // max 64
};
struct SkinWorkspace {
  SkinTransform *transforms;
  uint8_t transformCount;
  Vertex *vertices;
  uint16_t vertexCount;
};
// Skinned vertices into work.vertices: a local pose per bone (null = bind pose)
// and one weight record per vertex. Register a mesh over work.vertices and
// r3d::touch() it after each call.
bool skin(const Skeleton &skeleton, const Pose *localPoses, const Mesh &mesh,
          const BoneWeights *weights, uint16_t weightCount, const SkinWorkspace &work);

}  // namespace arc::r3d

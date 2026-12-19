// soft3d: the software render3d driver (render3d.h), built on the Jet rasterizer.
// It draws 160 x 120 RGB565 with a 16-bit depth buffer on the CPU, for ESP32 and
// ESP32-S3 boards and for the simulator. Its memory comes from the game's budget.
#include <arclet/render3d.h>
#include <arclet/system_api.h>
#include <math.h>
#include <new>
#include <string.h>
#include "../../../third_party/jet/src/Renderer.hpp"

#ifdef __XTENSA__
// Newlib's sqrtf references errno even for a non-negative squared length.
// The driver runs on the game task and does not link the rest of libc.
extern "C" int *__errno() {
  static int error;
  return &error;
}
#endif

// Only nearPlane and farPlane are read by Jet's rasterizer. The driver supplies
// projection and already-normalized light directions, not Jet Scene angles.
Renderer::Camera::Camera() : fov(0), halfFOV(0), tanHalfFOV(0), fovFactor(0) {
  nearPlane = 0;
  farPlane = 65535;
}
Renderer::AmbientLight::AmbientLight(Color c) : color(c) {}
Renderer::DirectionalLight::DirectionalLight(Vector3 unit, Color c, uint16_t power)
    : direction{}, color(c), intensity(power), worldLightDir(unit), lightDir(unit) {}

namespace soft3d {
namespace {
constexpr int kWidth = ARC_R3D_WIDTH, kHeight = ARC_R3D_HEIGHT, kPixels = kWidth * kHeight;
constexpr int kNear = 8, kFar = 4096, kFocal = 96;
constexpr unsigned kMaxTranslucent = 4096, kEffects = ARC_R3D_EFFECTS;
constexpr uint16_t kEffectMask = 1u << ARC_FX3_CEL | 1u << ARC_FX3_CHROMATIC | 1u << ARC_FX3_ANTIALIAS |
                                 1u << ARC_FX3_BLOOM | 1u << ARC_FX3_MOTION;

ArcSys bound{};  // the console's interfaces, bound once when the driver starts
const ArcSys &sys() { return bound; }

// A quarter wave in Q10 keeps trig out of libm and needs just 182 bytes.
float sine(int angle) {
  static constexpr int16_t quarter[] = {
    0, 18, 36, 54, 71, 89, 107, 125, 143, 160, 178, 195, 213,
    230, 248, 265, 282, 299, 316, 333, 350, 367, 384, 400, 416, 433,
    449, 465, 481, 496, 512, 527, 543, 558, 573, 587, 602, 616, 630,
    644, 658, 672, 685, 698, 711, 724, 737, 749, 761, 773, 784, 796,
    807, 818, 828, 839, 849, 859, 868, 878, 887, 896, 904, 912, 920,
    928, 935, 943, 949, 956, 962, 968, 974, 979, 984, 989, 994, 998,
    1002, 1005, 1008, 1011, 1014, 1016, 1018, 1020, 1022, 1023, 1023, 1024, 1024,
  };
  angle %= 360;
  if (angle < 0) angle += 360;
  const int a = angle % 180;
  const int value = quarter[a > 90 ? 180 - a : a];
  return (angle >= 180 ? -value : value) / 1024.f;
}

struct Vec {
  float x, y, z;
  Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
  Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
  Vec operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec cross(Vec b) const { return {y*b.z - z*b.y, z*b.x - x*b.z, x*b.y - y*b.x}; }
  float dot(Vec b) const { return x*b.x + y*b.y + z*b.z; }
  Vector3 unit() const {
    const float d = dot(*this);
    if (!d) return {0, 0, 0};
    const float s = Renderer::FIXED_POINT_SCALE / sqrtf(d);
    return {int(x*s), int(y*s), int(z*s)};
  }
};
Vec vec(ArcPoint3 p) { return {float(p.x), float(p.y), float(p.z)}; }

// Columns of the local-to-world matrix: roll, then pitch, then yaw.
struct Basis {
  Vec right, up, forward;
  explicit Basis(const ArcPose3 &p) {
    const float sy = sine(p.yaw), cy = sine(p.yaw + 90);
    const float sp = sine(p.pitch), cp = sine(p.pitch + 90);
    const float sr = sine(p.roll), cr = sine(p.roll + 90);
    forward = {sy*cp, sp, cy*cp};
    const Vec r{cy, 0, -sy}, u = forward.cross(r);
    right = r*cr + u*sr;
    up = u*cr - r*sr;
  }
  Vec rotate(Vec p) const { return right*p.x + up*p.y + forward*p.z; }
  Vec inverse(Vec p) const { return {right.dot(p), up.dot(p), forward.dot(p)}; }
};
struct Transform {
  Basis basis;
  Vec origin;
  explicit Transform(const ArcPose3 &p) : basis(p), origin(vec(p.position)) {}
  Vec point(Vec p) const { return basis.rotate(p) + origin; }
};

struct ClipVertex { Vec p; float u, v; Vec normal; };
ClipVertex vertex(const ArcVertex3 &v) { return {vec(v.position), float(v.u), float(v.v), vec(v.normal)}; }

float distance(Vec p, int plane, int horizon) {
  switch (plane) {
    case 0: return p.z - kNear;
    case 1: return kFar - p.z;
    case 2: return (kWidth / 2) * p.z + kFocal * p.x;
    case 3: return (kWidth / 2) * p.z - kFocal * p.x;
    case 4: return horizon * p.z - kFocal * p.y;
    default: return (kHeight - horizon) * p.z + kFocal * p.y;
  }
}

// Sutherland-Hodgman in camera space. Each plane adds at most one vertex.
int clip(const ClipVertex *in, int n, ClipVertex *out, int plane, int horizon) {
  int count = 0;
  auto a = in[n-1];
  float da = distance(a.p, plane, horizon);
  for (int i = 0; i < n; ++i) {
    const auto &b = in[i];
    const float db = distance(b.p, plane, horizon);
    if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
      const float t = da / (da - db);
      if (count == 9) return 0;
      out[count++] = {a.p + (b.p - a.p)*t, a.u + (b.u - a.u)*t, a.v + (b.v - a.v)*t,
                      a.normal + (b.normal - a.normal)*t};
    }
    if (db >= 0) {
      if (count == 9) return 0;
      out[count++] = b;
    }
    a = b;
    da = db;
  }
  return count;
}

// Reciprocal depth interpolates linearly on screen; 65535 is the far end.
float encodedDepth(float z) { return 65535.f - (65535.f*kNear) / (z < kNear ? kNear : z); }
void project(const ClipVertex &v, int horizon, Renderer::RenderVertex &out) {
  const float inv = 1.f / (v.p.z < kNear ? kNear : v.p.z);
  const auto screen = [](float x, int limit) { return x < 0.f ? 0 : x > limit ? limit : int(x + .5f); };
  out.position = {screen(kWidth / 2 + v.p.x*kFocal*inv, kWidth),
                  screen(horizon - v.p.y*kFocal*inv, kHeight), int(encodedDepth(v.p.z))};
  out.uv = {int(v.u), int(v.v)};
}

bool valid(const ArcTexture3 &t) {
  return (!(t.flags & ARC_TEX3_COLOR_KEY) || !(t.flags & ARC_TEX3_BILINEAR)) && t.pixels && t.w && t.h &&
         t.w <= 1024 && t.h <= 1024;
}
bool valid(const ArcMesh3 &m) {
  if (!m.vertices || !m.faces || !m.materials || !m.vertex_count || !m.material_count) return false;
  for (unsigned i = 0; i < m.face_count; ++i) {
    const auto &f = m.faces[i];
    if (f.a >= m.vertex_count || f.b >= m.vertex_count || f.c >= m.vertex_count || f.material >= m.material_count)
      return false;
  }
  return true;
}
bool blends(const ArcMaterial3 &m) { return m.alpha < 255 || m.blend == ARC_BLEND_ADD; }

// ---- registered resources: one table of textures and meshes, by handle ----
struct Slot {
  uint8_t kind;  // 0 free, 1 texture, 2 mesh
  ArcTexture3 texture;
  ArcMesh3 mesh;
};
Slot *slots;
Slot *slotOf(int32_t h, uint8_t kind) {
  return slots && h >= 1 && h <= ARC_R3D_HANDLES && slots[h-1].kind == kind ? &slots[h-1] : nullptr;
}
int32_t store(uint8_t kind, const ArcTexture3 *t, const ArcMesh3 *m) {
  if (!slots) {
    slots = static_cast<Slot *>(sys().memory->alloc(sizeof(Slot) * ARC_R3D_HANDLES, 0));
    if (!slots) return ARC_GFX_ENOMEM;
    memset(slots, 0, sizeof(Slot) * ARC_R3D_HANDLES);
  }
  for (int i = 0; i < ARC_R3D_HANDLES; ++i) {
    if (slots[i].kind) continue;
    slots[i].kind = kind;
    if (t) slots[i].texture = *t;
    if (m) slots[i].mesh = *m;
    return i + 1;
  }
  return ARC_GFX_EFULL;
}

// ---- the frame ----
struct Draw {
  int32_t mesh;
  ArcDraw3 d;
};
struct TranslucentFace {
  float z;  // camera-space depth of the centroid
  uint16_t draw, face;
};
struct Frame {
  Renderer::Camera camera;
  Renderer::Rasterizer raster;
  uint16_t *color, *depth;
  int32_t surface;
  ArcView3 view{};
  bool open = false, ended = false;
  int endX = 0, endY = 0;
  Draw draws[ARC_R3D_DRAWS];
  unsigned drawCount = 0;
  uint8_t effects[kEffects][2];
  unsigned effectCount = 0;
  TranslucentFace *sort = nullptr;
  unsigned sortCapacity = 0;
  uint16_t *shadowMap = nullptr;
  unsigned shadowCells = 0;
  uint16_t *scratch = nullptr;  // effects that read neighbours; motion keeps history here
  bool history = false;
  Frame(uint16_t *c, uint16_t *d, int32_t s)
      : raster(c, kWidth, kHeight, d, &camera), color(c), depth(d), surface(s) {}
};
Frame *frame;

const ArcMaterial3 &surfaceOf(const ArcMesh3 &m, const ArcDraw3 &d, const ArcFace3 &f) {
  return d.material ? *d.material : m.materials[f.material];
}

ClipVertex meshVertex(const ArcMesh3 &m, const ArcDraw3 &d, unsigned index) {
  auto v = vertex(m.vertices[index]);
  if (d.morph && d.morph_weight) {
    const auto to = vertex(d.morph[index]);
    const float t = d.morph_weight / 255.f;
    v.p = v.p + (to.p - v.p)*t;
    v.normal = v.normal + (to.normal - v.normal)*t;
  }
  return v;
}

// One triangle in camera space with its material.
bool triangle(ClipVertex a, ClipVertex b, ClipVertex c, const ArcMaterial3 &mat, Vector3 direction) {
  Frame &fr = *frame;
  const int horizon = fr.view.horizon;
  const ArcTexture3 *tex = nullptr;
  if (mat.texture) {
    const Slot *s = slotOf(mat.texture, 1);
    if (!s || !valid(s->texture)) return false;
    tex = &s->texture;
  }
  if (!mat.alpha) return true;
  const auto flatNormal = (b.p-a.p).cross(c.p-a.p);
  const int mode = mat.shading;
  const bool lit = mat.blend != ARC_BLEND_ADD && mode != ARC_SHADE_UNLIT;
  const bool smooth = lit && (mode == ARC_SHADE_PHONG || mode == ARC_SHADE_GOURAUD);
  if (smooth) {
    auto fallback = [&](ClipVertex &v) {
      const auto n = (v.normal.dot(v.normal) ? v.normal : flatNormal).unit();
      v.normal = {float(n.x), float(n.y), float(n.z)};
    };
    fallback(a); fallback(b); fallback(c);
  }
  ClipVertex poly[2][9];
  auto *in = poly[0], *out = poly[1];
  in[0] = a; in[1] = b; in[2] = c;
  int n = 3;
  for (int plane = 0; plane < 6; ++plane) {
    // No work for planes the original triangle lies entirely inside.
    if (distance(a.p, plane, horizon) >= 0 && distance(b.p, plane, horizon) >= 0 &&
        distance(c.p, plane, horizon) >= 0) continue;
    n = clip(in, n, out, plane, horizon);
    if (n < 3) return true;
    auto *temp = in; in = out; out = temp;
  }

  // Jet borrows and only reads the diffuse map.
  Renderer::Texture texture(tex ? tex->w : 0, tex ? tex->h : 0, tex ? const_cast<uint16_t *>(tex->pixels) : nullptr,
                            tex && (tex->flags & ARC_TEX3_COLOR_KEY), tex ? tex->key : 0, false,
                            tex && (tex->flags & ARC_TEX3_CLAMP) ? Renderer::CLAMP : Renderer::WRAP);
  texture.bilinear = tex && (tex->flags & ARC_TEX3_BILINEAR);
  Renderer::Material material(mat.color, tex ? &texture : nullptr);
  using Mode = Renderer::ShadingMode;
  material.shadingMode = mat.blend == ARC_BLEND_ADD ? Mode::ADDITIVE : mode == ARC_SHADE_GOURAUD ? Mode::GOURAUD :
                         mode == ARC_SHADE_PHONG ? Mode::PHONG : lit ? Mode::FLAT : Mode::UNLIT;
  material.alpha = mat.alpha;
  material.perspectiveCorrect = !mat.affine;
  if (mode == ARC_SHADE_PHONG) {
    material.specular = mat.specular;
    material.specularExponent = mat.gloss;
  }
  const auto &light = fr.view.light;
  Renderer::DirectionalLight sun(direction, {255, 255, 255}, light.intensity);
  Renderer::AmbientLight ambient({light.ambient, light.ambient, light.ambient});
  Renderer::RenderVertex v[3]{};
  const Vector3 normal = lit && !smooth ? flatNormal.unit() : Vector3{};
  auto emit = [&](int i, Renderer::RenderVertex &o) {
    project(in[i], horizon, o);
    o.normal = smooth ? in[i].normal.unit() : normal;
  };
  emit(0, v[0]);
  emit(1, v[1]);
  for (int i = 2; i < n; ++i) {
    emit(i, v[2]);
    const auto &p = v[0].position, &q = v[1].position, &r = v[2].position;
    const int area = (q.x - p.x)*(r.y - p.y) - (q.y - p.y)*(r.x - p.x);
    if (area && !(area > 0 ? mat.cull == ARC_CULL_FRONT : mat.cull == ARC_CULL_BACK)) {
      fr.raster.drawTriangle(v[0], v[area > 0 ? 1 : 2], v[area > 0 ? 2 : 1], &material, lit ? &sun : nullptr,
                             lit ? &ambient : nullptr, false, false, blends(mat), -int(mat.depth_bias));
    }
    v[1] = v[2];
  }
  return true;
}

Vector3 cameraLight() {
  return Basis(frame->view.camera).inverse(vec(frame->view.light.direction)).unit();
}

// Draws the faces of one recorded draw: opaque or translucent ones.
void drawFaces(const Draw &dr, bool translucent) {
  const ArcMesh3 &m = slotOf(dr.mesh, 2)->mesh;
  const Basis camera(frame->view.camera), model(dr.d.pose);
  const Vec offset = vec(dr.d.pose.position) - vec(frame->view.camera.position);
  const auto direction = cameraLight();
  auto transform = [&](unsigned index) {
    auto v = meshVertex(m, dr.d, index);
    v.p = camera.inverse(model.rotate(v.p) + offset);
    v.normal = camera.inverse(model.rotate(v.normal));
    return v;
  };
  for (unsigned j = 0; j < m.face_count; ++j) {
    const auto &f = m.faces[j];
    const auto &mat = surfaceOf(m, dr.d, f);
    if (blends(mat) != translucent) continue;
    triangle(transform(f.a), transform(f.b), transform(f.c), mat, direction);
  }
}

// Heap sort without an allocation or recursive stack frames. The original
// keys make the comparison total and preserve submission order on ties.
bool earlier(TranslucentFace a, TranslucentFace b) {
  if (a.z != b.z) return a.z > b.z;
  if (a.draw != b.draw) return a.draw < b.draw;
  return a.face < b.face;
}
void down(TranslucentFace *a, unsigned count, unsigned i) {
  for (;;) {
    unsigned child = i*2+1;
    if (child >= count) return;
    if (child+1 < count && earlier(a[child], a[child+1])) ++child;
    if (!earlier(a[i], a[child])) return;
    const auto temp = a[i]; a[i] = a[child]; a[child] = temp;
    i = child;
  }
}
void order(TranslucentFace *faces, unsigned count) {
  for (unsigned i = count/2; i; --i) down(faces, count, i-1);
  while (count > 1) {
    --count;
    const auto temp = faces[0]; faces[0] = faces[count]; faces[count] = temp;
    down(faces, count, 0);
  }
}

bool translucentPass() {
  Frame &fr = *frame;
  unsigned count = 0;
  for (unsigned i = 0; i < fr.drawCount; ++i) {
    const ArcMesh3 &m = slotOf(fr.draws[i].mesh, 2)->mesh;
    for (unsigned j = 0; j < m.face_count; ++j) {
      const auto &mat = surfaceOf(m, fr.draws[i].d, m.faces[j]);
      if (blends(mat) && mat.alpha) ++count;
    }
  }
  if (!count) return true;
  if (count > kMaxTranslucent) return false;
  if (count > fr.sortCapacity) {
    auto *grown = static_cast<TranslucentFace *>(sys().memory->resize(fr.sort, count * sizeof(TranslucentFace), 1));
    if (!grown) return false;
    fr.sort = grown;
    fr.sortCapacity = count;
  }
  const Transform camera(fr.view.camera);
  unsigned n = 0;
  for (unsigned i = 0; i < fr.drawCount; ++i) {
    const auto &dr = fr.draws[i];
    const ArcMesh3 &m = slotOf(dr.mesh, 2)->mesh;
    const Transform model(dr.d.pose);
    for (unsigned j = 0; j < m.face_count; ++j) {
      const auto &f = m.faces[j];
      const auto &mat = surfaceOf(m, dr.d, f);
      if (!blends(mat) || !mat.alpha) continue;
      const Vec center = (meshVertex(m, dr.d, f.a).p + meshVertex(m, dr.d, f.b).p + meshVertex(m, dr.d, f.c).p)*(1.f/3);
      fr.sort[n++] = {camera.basis.forward.dot(model.point(center) - camera.origin), uint16_t(i), uint16_t(j)};
    }
  }
  order(fr.sort, n);
  const auto direction = cameraLight();
  for (unsigned i = 0; i < n; ++i) {
    const auto &item = fr.sort[i];
    const auto &dr = fr.draws[item.draw];
    const ArcMesh3 &m = slotOf(dr.mesh, 2)->mesh;
    const auto &f = m.faces[item.face];
    const Transform model(dr.d.pose);
    auto transform = [&](unsigned index) {
      auto v = meshVertex(m, dr.d, index);
      v.p = camera.basis.inverse(model.point(v.p) - camera.origin);
      v.normal = camera.basis.inverse(model.basis.rotate(v.normal));
      return v;
    };
    triangle(transform(f.a), transform(f.b), transform(f.c), surfaceOf(m, dr.d, f), direction);
  }
  return true;
}

// ---- shadows ----
struct LightVolume {
  Vec x, y, z, center;
  float pixelScale, depthScale;
  int resolution;
  Vec project(Vec point) const {
    const auto p = point - center;
    const float h = resolution * .5f;
    return {x.dot(p)*pixelScale + h, y.dot(p)*pixelScale + h, z.dot(p)*depthScale + 32767.f};
  }
};
float edge(Vec a, Vec b, float x, float y) { return (b.x-a.x)*(y-a.y) - (b.y-a.y)*(x-a.x); }
int mapBound(float x, int length) { return x < 0.f ? 0 : x >= length ? length-1 : int(x); }
void castTriangle(uint16_t *depth, int n, Vec a, Vec b, Vec c) {
  const float area = edge(a, b, c.x, c.y);
  if (area > -.00001f && area < .00001f) return;
  auto minimum = [](float p, float q, float r) { return p < q ? (p < r ? p : r) : (q < r ? q : r); };
  auto maximum = [](float p, float q, float r) { return p > q ? (p > r ? p : r) : (q > r ? q : r); };
  const float left = minimum(a.x, b.x, c.x), right = maximum(a.x, b.x, c.x);
  const float top = minimum(a.y, b.y, c.y), bottom = maximum(a.y, b.y, c.y);
  if (right < 0.f || bottom < 0.f || left >= n || top >= n) return;
  const int leftPixel = mapBound(left, n), rightPixel = mapBound(right, n);
  const int topPixel = mapBound(top, n), bottomPixel = mapBound(bottom, n);
  const float inv = 1.f/area;
  for (int y = topPixel; y <= bottomPixel; ++y) {
    for (int x = leftPixel; x <= rightPixel; ++x) {
      const float u = edge(b, c, x+.5f, y+.5f)*inv, v = edge(c, a, x+.5f, y+.5f)*inv;
      const float w = 1.f-u-v;
      if (u < 0.f || v < 0.f || w < 0.f) continue;
      const float z = a.z*u + b.z*v + c.z*w;
      if (z >= 0.f && z < depth[y*n+x]) depth[y*n+x] = uint16_t(z);
    }
  }
}
uint16_t darken(uint16_t color, unsigned loss) {
  const auto scale = 255-loss;
  return uint16_t((((color>>11)*scale+127)/255)<<11 | ((((color>>5)&63)*scale+127)/255)<<5 |
                  ((color&31)*scale+127)/255);
}

int32_t shadowMap(const ArcShadow3 &map) {
  Frame &fr = *frame;
  if (!map.strength) return 0;
  const int n = map.resolution, cells = n*n;
  const Vec sun = vec(fr.view.light.direction);
  const float length = sun.dot(sun);
  if (n < 16 || n > 128 || !map.half_extent || !map.half_depth || !length) return ARC_GFX_EINVAL;
  if (unsigned(cells) > fr.shadowCells) {
    auto *grown = static_cast<uint16_t *>(sys().memory->resize(fr.shadowMap, cells * sizeof(uint16_t), 1));
    if (!grown) return ARC_GFX_ENOMEM;
    fr.shadowMap = grown;
    fr.shadowCells = cells;
  }
  uint16_t *depthMap = fr.shadowMap;
  const Vec axis = sun*(-1.f/sqrtf(length));
  const Vec ref = (axis.y > .9f || axis.y < -.9f) ? Vec{1, 0, 0} : Vec{0, 1, 0};
  const Vec r = ref.cross(axis);
  const Vec x = r*(1.f/sqrtf(r.dot(r))), y = axis.cross(x);
  const float ds = 32767.f/map.half_depth, ps = n*.5f/map.half_extent;
  const LightVolume volume{x, y, axis, vec(map.center), ps, ds, n};
  for (int i = 0; i < cells; ++i) depthMap[i] = 0xffff;
  for (unsigned i = 0; i < fr.drawCount; ++i) {
    const auto &dr = fr.draws[i];
    if (dr.d.flags & ARC_DRAW3_NO_SHADOW) continue;
    const ArcMesh3 &m = slotOf(dr.mesh, 2)->mesh;
    const Transform model(dr.d.pose);
    for (unsigned j = 0; j < m.face_count; ++j) {
      const auto &f = m.faces[j];
      const auto &mat = surfaceOf(m, dr.d, f);
      if (blends(mat)) continue;
      if (mat.texture) {
        const Slot *s = slotOf(mat.texture, 1);
        if (s && (s->texture.flags & ARC_TEX3_COLOR_KEY)) continue;
      }
      auto caster = [&](uint16_t index) { return volume.project(model.point(meshVertex(m, dr.d, index).p)); };
      castTriangle(depthMap, n, caster(f.a), caster(f.b), caster(f.c));
    }
  }
  // The receiver is the already visible fragment in the opaque depth buffer.
  const Transform camera(fr.view.camera);
  const int horizon = fr.view.horizon;
  const Vec base = volume.project(camera.origin), forward = camera.basis.forward;
  const auto vector = [&](Vec v) { return Vec{x.dot(v)*ps, y.dot(v)*ps, axis.dot(v)*ds}; };
  const Vec dx = vector(camera.basis.right)*(1.f/kFocal);
  const Vec dy = vector(camera.basis.up)*(1.f/kFocal);
  const Vec dz = vector(forward);
  const float bias = map.bias*ds;
  for (int j = 0; j < kHeight; ++j) {
    const Vec row = dz + dy*float(horizon-j) - dx*float(kWidth/2);
    for (int i = 0; i < kWidth; ++i) {
      const int pixel = j*kWidth+i, reciprocal = 65535 - fr.depth[pixel];
      if (!reciprocal) continue;
      const Vec p = base + (row + dx*float(i))*(float(65535*kNear)/reciprocal);
      if (p.x < 0.f || p.y < 0.f || p.x >= n || p.y >= n || p.z <= bias || p.z >= 65535.f) continue;
      const auto occluded = [&](int u, int v) -> unsigned {
        return u >= 0 && u < n && v >= 0 && v < n && depthMap[v*n+u] < p.z-bias;
      };
      unsigned loss;
      if (map.pcf) {
        const int u = int(p.x+.5f)-1, v = int(p.y+.5f)-1;
        loss = map.strength*(occluded(u, v) + occluded(u+1, v) + occluded(u, v+1) + occluded(u+1, v+1))/4;
      } else {
        loss = map.strength*occluded(int(p.x), int(p.y));
      }
      if (loss) fr.color[pixel] = darken(fr.color[pixel], loss);
    }
  }
  return 0;
}

int32_t shadowPlane(const ArcShadow3 &plane) {
  Frame &fr = *frame;
  if (fr.view.light.direction.y <= 0 || plane.min_x >= plane.max_x || plane.min_z >= plane.max_z)
    return ARC_GFX_EINVAL;
  ArcMaterial3 matte;
  matte.color = plane.color;
  matte.alpha = plane.strength;
  // Screen rounding can put a coplanar shadow slightly behind the receiver.
  matte.depth_bias = -16;
  const Basis camera(fr.view.camera);
  const Vec eye = vec(fr.view.camera.position), sun = vec(fr.view.light.direction);
  for (unsigned i = 0; i < fr.drawCount; ++i) {
    const auto &dr = fr.draws[i];
    if (dr.d.flags & ARC_DRAW3_NO_SHADOW) continue;
    const ArcMesh3 &m = slotOf(dr.mesh, 2)->mesh;
    const Transform model(dr.d.pose);
    auto projectShadow = [&](unsigned index) {
      auto point = model.point(meshVertex(m, dr.d, index).p);
      if (point.y > plane.plane_y) point = point - sun*((point.y - plane.plane_y) / sun.y);
      point.y = plane.plane_y;
      return point;
    };
    for (unsigned j = 0; j < m.face_count; ++j) {
      const auto &f = m.faces[j];
      Vec poly[2][7];
      auto *in = poly[0], *out = poly[1];
      in[0] = projectShadow(f.a);
      in[1] = projectShadow(f.b);
      in[2] = projectShadow(f.c);
      int n = 3;
      for (int side = 0; side < 4 && n >= 3; ++side) {
        auto evaluate = [&](Vec p) {
          switch (side) {
            case 0: return p.x - plane.min_x;
            case 1: return plane.max_x - p.x;
            case 2: return p.z - plane.min_z;
            default: return plane.max_z - p.z;
          }
        };
        Vec prev = in[n-1];
        float d = evaluate(prev);
        int count = 0;
        for (int k = 0; k < n; ++k) {
          const Vec cur = in[k];
          const float e = evaluate(cur);
          if ((d > 0 && e < 0) || (d < 0 && e > 0)) {
            if (count == 7) { count = 0; break; }
            out[count++] = prev + (cur - prev)*(d/(d-e));
          }
          if (e >= 0) {
            if (count == 7) { count = 0; break; }
            out[count++] = cur;
          }
          prev = cur;
          d = e;
        }
        n = count;
        auto *temp = in; in = out; out = temp;
      }
      for (int k = 0; k < n; ++k) in[k] = camera.inverse(in[k] - eye);
      for (int k = 2; k < n; ++k)
        triangle({in[0], 0, 0, {}}, {in[k-1], 0, 0, {}}, {in[k], 0, 0, {}}, matte, {});
    }
  }
  return 0;
}

// ---- effects ----
struct RGB {
  unsigned r, g, b;
  explicit RGB(uint16_t c) : r(c >> 11), g((c >> 5) & 63), b(c & 31) {}
  RGB(unsigned r_, unsigned g_, unsigned b_) : r(r_), g(g_), b(b_) {}
  uint16_t pack() const { return uint16_t((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b)); }
  unsigned luma() const { return (r + 3*g + b) / 4; }
  RGB operator+(RGB q) const { return {r+q.r, g+q.g, b+q.b}; }
  RGB operator/(unsigned divisor) const { return {r/divisor, g/divisor, b/divisor}; }
};
RGB blend(RGB a, RGB b, unsigned t) {
  return {(a.r*(255-t)+b.r*t+127)/255, (a.g*(255-t)+b.g*t+127)/255, (a.b*(255-t)+b.b*t+127)/255};
}

bool applyEffect(int e, unsigned strength, bool &motion) {
  Frame &fr = *frame;
  uint16_t *out = fr.color;
  if (e == ARC_FX3_CEL) {
    const unsigned step = 2 + strength/32;
    for (int i = 0; i < kPixels; ++i) {
      const RGB a(out[i]);
      out[i] = RGB(a.r/step*step, a.g/step*step, a.b/step*step).pack();
    }
    return true;
  }
  if (!fr.scratch) {
    fr.scratch = static_cast<uint16_t *>(sys().memory->alloc(kPixels * sizeof(uint16_t), 1));
    if (!fr.scratch) return false;
    fr.history = false;
  }
  uint16_t *in = fr.scratch;
  if (e == ARC_FX3_MOTION) {
    for (int i = 0; i < kPixels; ++i) {
      const auto current = out[i];
      if (fr.history) out[i] = blend(RGB(current), RGB(in[i]), strength).pack();
      in[i] = current;
    }
    motion = true;
    return true;
  }
  motion = false;  // the scratch frame no longer holds the last picture
  for (int i = 0; i < kPixels; ++i) in[i] = out[i];
  for (int y = 0; y < kHeight; ++y) for (int x = 0; x < kWidth; ++x) {
    const int i = y*kWidth+x;
    const RGB c(in[i]);
    if (e == ARC_FX3_CHROMATIC) {
      const int shift = 1 + strength/64;
      const RGB left(in[x < shift ? i-x : i-shift]), right(in[x+shift >= kWidth ? i+kWidth-1-x : i+shift]);
      out[i] = RGB(left.r, c.g, right.b).pack();
    } else {
      const RGB l(in[x == 0 ? i : i-1]), r(in[x == kWidth-1 ? i : i+1]);
      const RGB u(in[y == 0 ? i : i-kWidth]), d(in[y == kHeight-1 ? i : i+kWidth]);
      if (e == ARC_FX3_BLOOM) {
        auto high = [](RGB p) { return RGB(p.r > 20 ? p.r-20 : 0, p.g > 40 ? p.g-40 : 0, p.b > 20 ? p.b-20 : 0); };
        out[i] = (c + blend(RGB(0), (high(c)+high(l)+high(r)+high(u)+high(d))/5, strength)).pack();
      } else {
        const int horizontal = int(l.luma()) - int(r.luma());
        const int vertical = int(u.luma()) - int(d.luma());
        if (horizontal > 13 || horizontal < -13 || vertical > 13 || vertical < -13)
          out[i] = blend(c, (l+r+u+d)/4, strength).pack();
      }
    }
  }
  return true;
}

// ---- picking: the nearest tagged triangle under a point, checked against depth ----
uint32_t pickAt(int px, int py) {
  Frame &fr = *frame;
  const int horizon = fr.view.horizon;
  const float sx = px + .5f, sy = py + .5f;
  float best = 65536.f;
  uint32_t tag = 0;
  const Basis camera(fr.view.camera);
  for (unsigned i = 0; i < fr.drawCount; ++i) {
    const auto &dr = fr.draws[i];
    if (!dr.d.tag) continue;
    const Slot *slot = slotOf(dr.mesh, 2);
    if (!slot) continue;
    const ArcMesh3 &m = slot->mesh;
    const Basis model(dr.d.pose);
    const Vec offset = vec(dr.d.pose.position) - vec(fr.view.camera.position);
    auto screen = [&](unsigned index, Vec &out) {
      const Vec p = camera.inverse(model.rotate(vec(m.vertices[index].position)) + offset);
      if (p.z < kNear) return false;
      out = {kWidth / 2 + p.x*kFocal/p.z, horizon - p.y*kFocal/p.z, encodedDepth(p.z)};
      return true;
    };
    for (unsigned j = 0; j < m.face_count; ++j) {
      const auto &f = m.faces[j];
      Vec a, b, c;
      if (!screen(f.a, a) || !screen(f.b, b) || !screen(f.c, c)) continue;
      const float area = edge(a, b, c.x, c.y);
      if (area > -.00001f && area < .00001f) continue;
      const float u = edge(b, c, sx, sy)/area, v = edge(c, a, sx, sy)/area, w = 1.f-u-v;
      if (u < 0.f || v < 0.f || w < 0.f) continue;
      const float z = a.z*u + b.z*v + c.z*w;
      if (z < best) best = z, tag = dr.d.tag;
    }
  }
  // Something untagged and opaque in front hides it.
  if (tag && fr.depth[py*kWidth+px] + 96.f < best) return 0;
  return tag;
}

// ---- the table ----
void close() {
  if (frame) {
    auto *fr = frame;
    frame = nullptr;
    if (fr->sort) sys().memory->free(fr->sort);
    if (fr->shadowMap) sys().memory->free(fr->shadowMap);
    if (fr->scratch) sys().memory->free(fr->scratch);
    sys().memory->free(fr->depth);
    sys().gfx->release(fr->surface);
    fr->~Frame();
    sys().memory->free(fr);
  }
  if (slots) sys().memory->free(slots);
  slots = nullptr;
}

int32_t texture(const ArcTexture3 *t) {
  if (!t || !valid(*t)) return ARC_GFX_EINVAL;
  return store(1, t, nullptr);
}
int32_t mesh(const ArcMesh3 *m) {
  if (!m || !valid(*m)) return ARC_GFX_EINVAL;
  return store(2, nullptr, m);
}
// The driver reads registered data when it draws, so a change needs no copy.
void touch(int32_t) {}
void release(int32_t h) {
  if (Slot *s = slotOf(h, 1)) s->kind = 0;
  if (Slot *s = slotOf(h, 2)) {
    s->kind = 0;
    if (frame) frame->drawCount = 0;  // recorded draws may name it
  }
}

int32_t begin(const ArcView3 *view) {
  if (!view) return ARC_GFX_EINVAL;
  ArcDisplayInfo display{};
  sys().display->info(&display);
  if (display.panel != ARC_PANEL_COLOR) return ARC_GFX_EUNSUPPORTED;
  if (!frame) {
    void *storage = sys().memory->alloc(sizeof(Frame), 0);
    if (!storage) return ARC_GFX_ENOMEM;
    uint8_t *pixels = nullptr;
    // Keyed: a see-through view leaves the canvas wherever it drew nothing.
    const int32_t surface = sys().gfx->surface(kWidth, kHeight, ARC_PIXELS_RGB565, 0, &pixels);
    auto *depth = surface > 0 ? static_cast<uint16_t *>(sys().memory->alloc(kPixels * sizeof(uint16_t), 1)) : nullptr;
    if (!depth) {
      if (surface > 0) sys().gfx->release(surface);
      sys().memory->free(storage);
      return surface == ARC_GFX_EINVAL ? ARC_GFX_EINVAL : ARC_GFX_ENOMEM;
    }
    frame = new (storage) Frame(reinterpret_cast<uint16_t *>(pixels), depth, surface);
  }
  Frame &fr = *frame;
  fr.view = *view;
  if (fr.view.horizon <= 0 || fr.view.horizon >= kHeight) fr.view.horizon = kHeight / 2;
  fr.raster.wireframeMode = view->flags & ARC_VIEW3_WIREFRAME;
  fr.drawCount = fr.effectCount = 0;
  fr.open = true;
  fr.ended = false;
  for (int i = 0; i < kPixels; i++) {
    fr.color[i] = view->clear;
    fr.depth[i] = 0xffff;
  }
  return 0;
}

int32_t draw(int32_t meshHandle, const ArcDraw3 *d) {
  if (!frame || !frame->open || !d) return ARC_GFX_EINVAL;
  const Slot *s = slotOf(meshHandle, 2);
  if (!s) return ARC_GFX_EINVAL;
  if (frame->drawCount == ARC_R3D_DRAWS) return ARC_GFX_EFULL;
  Draw &dr = frame->draws[frame->drawCount++];
  dr.mesh = meshHandle;
  dr.d = *d;
  drawFaces(dr, false);
  return 0;
}

int32_t face(const ArcVertex3 *v, const ArcMaterial3 *m) {
  if (!frame || !frame->open || !v || !m) return ARC_GFX_EINVAL;
  return triangle(vertex(v[0]), vertex(v[1]), vertex(v[2]), *m, vec(frame->view.light.direction).unit())
             ? 0 : ARC_GFX_EINVAL;
}

int32_t shadow(const ArcShadow3 *s) {
  if (!frame || !frame->open || !s) return ARC_GFX_EINVAL;
  if (s->kind == ARC_SHADOW3_MAP) return shadowMap(*s);
  if (s->kind == ARC_SHADOW3_PLANE) return shadowPlane(*s);
  return ARC_GFX_EINVAL;
}

int32_t effect(uint32_t e, uint32_t strength) {
  if (!frame || !frame->open) return ARC_GFX_EINVAL;
  if (e > 15 || !(kEffectMask & (1u << e))) return ARC_GFX_EUNSUPPORTED;
  if (frame->effectCount == kEffects) return ARC_GFX_EFULL;
  frame->effects[frame->effectCount][0] = uint8_t(e);
  frame->effects[frame->effectCount++][1] = uint8_t(strength > 255 ? 255 : strength);
  return 0;
}

int32_t end(int x, int y) {
  if (!frame || !frame->open) return ARC_GFX_EINVAL;
  Frame &fr = *frame;
  int32_t result = translucentPass() ? 0 : ARC_GFX_ENOMEM;
  bool motion = false;
  for (unsigned i = 0; i < fr.effectCount; ++i)
    if (fr.effects[i][1] && !applyEffect(fr.effects[i][0], fr.effects[i][1], motion)) result = ARC_GFX_ENOMEM;
  fr.history = motion;  // motion blends with the last frame that asked for it
  // The key colour means "not drawn": geometry of that exact colour moves one step.
  const bool seeThrough = fr.view.flags & ARC_VIEW3_SEE_THROUGH;
  for (int i = 0; i < kPixels; ++i) {
    uint16_t &c = fr.color[i];
    if (seeThrough && fr.depth[i] == 0xffff && c == fr.view.clear) c = ARC_RGB565_KEY;
    else if (c == ARC_RGB565_KEY) c ^= 0x0020;
  }
  fr.open = false;
  fr.ended = true;
  fr.endX = x;
  fr.endY = y;
  sys().gfx->touch(fr.surface);
  sys().gfx->camera(0, 0);
  sys().gfx->clip(0, 0, 0, 0);
  sys().gfx->draw(fr.surface, 0, x, y, 0);
  return result;
}

uint32_t pick(int x, int y) {
  if (!frame || !frame->ended) return 0;
  x -= frame->endX;
  y -= frame->endY;
  if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return 0;
  return pickAt(x, y);
}

constexpr ArcRender3d kTable = {sizeof(ArcRender3d), ARC_R3D_VERSION, kEffectMask, 0, close, texture, mesh, touch,
                                release, begin, draw, face, shadow, effect, end, pick};
}  // namespace
}  // namespace soft3d

extern "C" const ArcRender3d *arc_driver_main(const ArcDriverHost *host) {
  if (!host || host->size < sizeof(ArcDriverHost) || host->version != ARC_R3D_VERSION || !host->host ||
      host->host->abi_major != ARC_ABI_MAJOR)
    return nullptr;
  arc_sys_bind(host->host, &soft3d::bound);
  if (!soft3d::bound.core || !soft3d::bound.display || !soft3d::bound.gfx || !soft3d::bound.memory) return nullptr;
  soft3d::frame = nullptr;
  soft3d::slots = nullptr;
  return &soft3d::kTable;
}

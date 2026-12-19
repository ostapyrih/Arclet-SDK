// Game-side helpers of <arclet/r3d.h>: the canvas, keyframes and skinning. The
// rendering itself is the console's render3d driver.
#include <arclet/r3d.h>

namespace arc::r3d {
namespace {
int mix(int a, int b, uint32_t t, uint32_t duration) { return a + int((int64_t(b-a)*t) / duration); }
int16_t angle(int a, int b, uint32_t t, uint32_t duration) {
  const int delta = (((b-a) % 360 + 540) % 360) - 180;
  return int16_t(mix(a % 360, a % 360 + delta, t, duration) % 360);
}

// 1/sqrt(x) without libm: a first guess from the float's bits, then Newton.
float invSqrt(float x) {
  union { float f; uint32_t i; } u{x};
  u.i = 0x5f3759df - (u.i >> 1);
  for (int k = 0; k < 3; ++k) u.f *= 1.5f - .5f*x*u.f*u.f;
  return u.f;
}

float sine(int a) {
  static constexpr int16_t quarter[] = {
    0, 18, 36, 54, 71, 89, 107, 125, 143, 160, 178, 195, 213,
    230, 248, 265, 282, 299, 316, 333, 350, 367, 384, 400, 416, 433,
    449, 465, 481, 496, 512, 527, 543, 558, 573, 587, 602, 616, 630,
    644, 658, 672, 685, 698, 711, 724, 737, 749, 761, 773, 784, 796,
    807, 818, 828, 839, 849, 859, 868, 878, 887, 896, 904, 912, 920,
    928, 935, 943, 949, 956, 962, 968, 974, 979, 984, 989, 994, 998,
    1002, 1005, 1008, 1011, 1014, 1016, 1018, 1020, 1022, 1023, 1023, 1024, 1024,
  };
  a %= 360;
  if (a < 0) a += 360;
  const int b = a % 180;
  const int value = quarter[b > 90 ? 180 - b : b];
  return (a >= 180 ? -value : value) / 1024.f;
}

struct Vec {
  float x, y, z;
  Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
  Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
  Vec operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec cross(Vec b) const { return {y*b.z - z*b.y, z*b.x - x*b.z, x*b.y - y*b.x}; }
  float dot(Vec b) const { return x*b.x + y*b.y + z*b.z; }
};
Vec vec(Point p) { return {float(p.x), float(p.y), float(p.z)}; }

// Columns of the local-to-parent matrix: roll, then pitch, then yaw.
struct Basis {
  Vec right, up, forward;
  explicit Basis(const Pose &p) {
    const float sy = sine(p.yaw), cy = sine(p.yaw + 90);
    const float sp = sine(p.pitch), cp = sine(p.pitch + 90);
    const float sr = sine(p.roll), cr = sine(p.roll + 90);
    forward = {sy*cp, sp, cy*cp};
    const Vec r{cy, 0, -sy}, u = forward.cross(r);
    right = r*cr + u*sr;
    up = u*cr - r*sr;
  }
};

// A rigid transform uses basis columns followed by translation.
Vec column(const float *m, int i) { return {m[i], m[i+1], m[i+2]}; }
Vec rotate(const float *m, Vec v) { return column(m, 0)*v.x + column(m, 3)*v.y + column(m, 6)*v.z; }
Vec unrotate(const float *m, Vec v) { return {column(m, 0).dot(v), column(m, 3).dot(v), column(m, 6).dot(v)}; }
void put(float *out, int offset, Vec v) { out[offset] = v.x; out[offset+1] = v.y; out[offset+2] = v.z; }
void rigid(float *out, const Pose &local, const float *parent) {
  const Basis basis(local);
  for (int i = 0; i < 3; ++i) {
    const Vec r = i == 0 ? basis.right : i == 1 ? basis.up : basis.forward;
    put(out, i*3, parent ? rotate(parent, r) : r);
  }
  const Vec origin = vec(local.position);
  put(out, 9, parent ? rotate(parent, origin) + column(parent, 9) : origin);
}
int16_t quantize(float v) {
  if (v <= -32768.f) return -32768;
  if (v >= 32767.f) return 32767;
  return int16_t(v < 0.f ? v-.5f : v+.5f);
}
}  // namespace

bool canvas() {
  // The 3D view is 160x120; a colour panel shows it at the largest scale that fits.
  if (monoPanel() || arc_canvas_open(arc_sys, ARC_R3D_WIDTH, ARC_R3D_HEIGHT, ARC_R3D_WIDTH, ARC_R3D_HEIGHT,
                                     1u << ARC_CANVAS_INDEX8, nullptr) != 0)
    return false;
  uint16_t palette[256];
  for (int i = 0; i < 256; i++)
    palette[i] = uint16_t(((i >> 5) * 31 / 7 << 11) | (((i >> 2) & 7) * 9 << 5) | ((i & 3) * 31 / 3));
  palette[254] = 0xffff;
  sys().gfx->palette(0, 256, palette);
  return true;
}

bool samplePose(const Keyframe *keys, uint16_t count, uint32_t tick, Playback playback, Pose &pose) {
  if (!keys || !count || keys[0].tick) return false;
  for (unsigned i = 1; i < count; ++i) if (keys[i].tick <= keys[i-1].tick) return false;
  const unsigned end = keys[count-1].tick;
  if (!end || (playback == Playback::Once && tick >= end)) {
    pose = keys[count-1].pose;
    return true;
  }
  tick %= end;
  unsigned i = 1;
  while (tick > keys[i].tick) ++i;
  const auto &a = keys[i-1].pose, &b = keys[i].pose;
  const auto t = tick - keys[i-1].tick, dt = uint32_t(keys[i].tick - keys[i-1].tick);
  pose.position = {int16_t(mix(a.position.x, b.position.x, t, dt)), int16_t(mix(a.position.y, b.position.y, t, dt)),
                   int16_t(mix(a.position.z, b.position.z, t, dt))};
  pose.yaw = angle(a.yaw, b.yaw, t, dt);
  pose.pitch = angle(a.pitch, b.pitch, t, dt);
  pose.roll = angle(a.roll, b.roll, t, dt);
  return true;
}

bool skin(const Skeleton &skeleton, const Pose *localPoses, const Mesh &mesh, const BoneWeights *weights,
          uint16_t weightCount, const SkinWorkspace &work) {
  const unsigned n = skeleton.count;
  if (!n || n > 64 || !skeleton.bones || !weights || !mesh.vertices || !work.vertices || !work.transforms ||
      work.transformCount < n || work.vertexCount < mesh.vertex_count || weightCount != mesh.vertex_count)
    return false;
  const auto dst = reinterpret_cast<uintptr_t>(work.vertices);
  const auto src = reinterpret_cast<uintptr_t>(mesh.vertices);
  if ((src < dst ? dst-src : src-dst) < mesh.vertex_count*sizeof(Vertex)) return false;
  // Validate hierarchy and all influences before any output is modified.
  for (unsigned i = 0; i < n; ++i) {
    const auto p = skeleton.bones[i].parent;
    if (p < -1 || p >= int(i)) return false;
  }
  for (unsigned i = 0; i < weightCount; ++i) {
    unsigned sum = 0;
    for (unsigned j = 0; j < 4; ++j) {
      const auto w = weights[i].weights[j];
      if (w && weights[i].joints[j] >= n) return false;
      sum += w;
    }
    if (sum != 255) return false;
  }
  if (!localPoses) {
    for (unsigned i = 0; i < mesh.vertex_count; ++i) work.vertices[i] = mesh.vertices[i];
    return true;
  }
  for (unsigned i = 0; i < n; ++i) {
    const auto &bone = skeleton.bones[i];
    const SkinTransform *parent = bone.parent == -1 ? nullptr : work.transforms + bone.parent;
    auto &m = work.transforms[i];
    rigid(m.inBind, bone.bind, parent ? parent->inBind : nullptr);
    rigid(m.localToMesh, localPoses[i], parent ? parent->localToMesh : nullptr);
  }
  for (unsigned i = 0; i < mesh.vertex_count; ++i) {
    const auto base = mesh.vertices[i];
    const auto p = vec(base.position), normal = vec(base.normal);
    Vec skinned{}, normalOut{};
    for (unsigned j = 0; j < 4; ++j) {
      const auto w = weights[i].weights[j];
      if (!w) continue;
      const auto &m = work.transforms[weights[i].joints[j]];
      const float t = w/255.f;
      skinned = skinned + (rotate(m.localToMesh, unrotate(m.inBind, p - column(m.inBind, 9))) +
                           column(m.localToMesh, 9))*t;
      normalOut = normalOut + rotate(m.localToMesh, unrotate(m.inBind, normal))*t;
    }
    const float d = normalOut.dot(normalOut);
    const Vec unit = d ? normalOut*(1024.f*invSqrt(d)) : Vec{0, 0, 0};
    Vertex &out = work.vertices[i];
    out.position = {quantize(skinned.x), quantize(skinned.y), quantize(skinned.z)};
    out.u = base.u;
    out.v = base.v;
    out.normal = {int16_t(unit.x), int16_t(unit.y), int16_t(unit.z)};
  }
  return true;
}

}  // namespace arc::r3d

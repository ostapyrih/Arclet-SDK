// Sunset Circuit: a road of camera-space quads, instanced trackside signs and a
// car, drawn by the console's 3D driver.
#include <arclet/arclet.h>
#include <arclet/r3d.h>
#include <stdio.h>
#include <initializer_list>

namespace {
using namespace arc::r3d;
constexpr Point p(int x, int y, int z) { return {int16_t(x), int16_t(y), int16_t(z)}; }
constexpr int ground = -36;
constexpr uint16_t ink = 0x1845, road = 0x39ac, cream = 0xff57, orange = 0xfbe0;
constexpr uint16_t violet = 0x692f, coral = 0xfb6a, rose = 0xe9ee;

void quad(Point a, Point b, Point c, Point d, uint16_t color) {
  triangle(a, b, c, color);
  triangle(a, c, d, color);
}

// The sky, the sun and the grass, in 2D behind a see-through 3D view.
void sky() {
  const uint16_t bands[] = {0x3953, 0x7ab5, 0x9ab5, 0xbaf5, 0xeaf0, 0xfb6a, 0xfca9, 0xfda9};
  for (int y = 0; y < 49; y += 7) arc::fillRect(0, y, width, y + 7 > 49 ? 49 - y : 7, color(bands[y / 7]));
  arc::fillRect(0, 49, width, height - 49, color(0x24eb));
  for (int y = 13; y < 43; ++y) {  // the sun, with sunset stripes below its middle
    const int dy = y - 28;
    if (y >= 29 && y % 4 == 0) continue;
    int half = 0;
    while ((half + 1) * (half + 1) + dy * dy < 15 * 15) ++half;
    if (dy * dy < 15 * 15) arc::fillRect(112 - half, y, 2 * half + 1, 1, color(cream));
  }
}

void landscape() {
  // Two layers of hand-cut distant ridges.
  const int peaks[] = {13, 30, 11, 24, 6, 14, 3, 10, 4, 14, 8, 24, 11, 17};
  for (int i = 0; i < 13; i++) {
    int x = (i - 7) * 132;
    triangle(p(x, -36, 920), p(x + 135, peaks[i] * 8, 920), p(x + 300, -36, 920), 0x922f);
    triangle(p(x, -36, 800), p(x + 80, peaks[12-i] * 4, 800), p(x + 270, -36, 800), violet);
  }
}

// One small mesh, drawn at trackside. The chevron is a 4 x 4 texture; the back
// and sides share a flat-lit material. UV repeats across its width.
constexpr uint16_t arrows[] = {cream, ink, ink, ink, ink, cream, ink, ink,
                               ink, ink, cream, ink, ink, cream, ink, ink};
constexpr Texture paint{arrows, 4, 4};
Material colors[] = {{cream, ARC_SHADE_FLAT}, {orange, ARC_SHADE_FLAT}};
constexpr Vertex vertices[] = {
    {{-17, -8, -3}, 0, 1024}, {{-17, 8, -3}, 0, 0},
    {{17, 8, -3}, 2048, 0}, {{17, -8, -3}, 2048, 1024},
    {{-17, -8, 3}}, {{-17, 8, 3}}, {{17, 8, 3}}, {{17, -8, 3}}};
constexpr Face faces[] = {
    {0, 1, 2, 0}, {0, 2, 3, 0}, {4, 6, 5, 1}, {4, 7, 6, 1},
    {0, 4, 5, 1}, {0, 5, 1, 1}, {2, 6, 7, 1}, {2, 7, 3, 1},
    {1, 5, 6, 1}, {1, 6, 2, 1}, {0, 3, 7, 1}, {0, 7, 4, 1}};

// Triangle wave sampled at the road edges. The camera moves along +Z.
int curve(int d) {
  int t = d % 1280;
  if (t > 640) t = 1280 - t;
  return (t - 320) * 3 / 10;
}

void track(int signMesh, int distance, int carX) {
  int start = 32 - distance % 32;
  int camera = curve(distance + 76) + carX * 2 / 3;
  View view;
  view.camera.position = p(camera, 0, 0);
  view.light = {{1, 1, -3}, 230, 64};
  view.horizon = 44;
  view.flags = ARC_VIEW3_SEE_THROUGH;
  sky();
  begin(view);
  landscape();
  for (int i = 0; i < 22; i++) {
    int z0 = start + i * 32, z1 = z0 + 32;
    if (z1 < 42) continue;
    if (z0 < 38) z0 = 38;
    int a = curve(distance + z0) - camera, b = curve(distance + z1) - camera;
    int band = (distance + z1) / 32;
    auto strip = [&](int left, int right, uint16_t color) {
      quad(p(a + left, ground, z0), p(a + right, ground, z0), p(b + right, ground, z1), p(b + left, ground, z1), color);
    };
    strip(-57, 57, road);
    for (int sign : {-1, 1}) {
      strip(sign * 57, sign * 63, band % 2 ? rose : cream);
      strip(sign * 52, sign * 54, cream);
      if (band % 3 == 0) {
        const int x = b + sign * 84;
        quad(p(x - 2, ground, z1), p(x + 2, ground, z1), p(x + 2, -15, z1), p(x - 2, -15, z1), ink);
        if (sign < 0 && band % 6 == 0) {
          Pose pose{p(x + camera, -10, z1), -22};
          draw(signMesh, pose);
          continue;
        }
        triangle(p(x - 17, -23, z1), p(x, 29, z1), p(x, -23, z1), 0x0349);
        triangle(p(x + 17, -23, z1), p(x, 29, z1), p(x, -23, z1), 0x1128);
      }
    }
    if (band % 3 == 0) strip(-1, 1, 0xfe40);
  }
}

void car(int x, int steer, bool braking) {
  auto body = [&](int dx, int dy, int z) { return p(x + dx + steer * (z - 64) / 7, ground + dy, z); };
  auto panel = [&](int left, int right, int bottom, int top, int z, uint16_t color) {
    quad(body(left, bottom, z), body(right, bottom, z), body(right, top, z), body(left, top, z), color);
  };
  // Bodywork, wheel arches, rear glass and roof. The rear faces the camera.
  panel(-13, 13, 2, 11, 66, 0xb126);
  for (int side : {-1, 1}) {
    panel(9 * side, 14 * side, 0, 6, 65, ink);
    quad(body(side * 13, 3, 66), body(side * 13, 11, 66), body(side * 11, 9, 98), body(side * 11, 3, 98), rose);
  }
  quad(body(-13, 11, 66), body(13, 11, 66), body(11, 10, 98), body(-11, 10, 98), coral);
  quad(body(-11, 11, 71), body(11, 11, 71), body(8, 18, 83), body(-8, 18, 83), ink);
  quad(body(-8, 18, 83), body(8, 18, 83), body(8, 17, 93), body(-8, 17, 93), orange);
  for (int side : {-1, 1}) panel(5 * side, 12 * side, 7, 10, 65, braking ? 0xffff : 0xf800);
  panel(-4, 4, 5, 7, 65, cream);
  panel(-10, 10, 2, 4, 64, ink);
  panel(-15, 15, 12, 13, 65, orange);
  for (int side : {-1, 1}) panel(9 * side, 10 * side, 10, 12, 65, ink);
}
}  // namespace

extern "C" int game_main(const ArcSys *sys) {
  if (!available() || !canvas()) {
    sys->core->log("Sunset Circuit needs a colour display with the 3D driver");
    return 0;
  }
  colors[0].texture = texture(paint);
  Mesh sign{};
  sign.vertices = vertices, sign.faces = faces, sign.materials = colors;
  sign.vertex_count = 8, sign.face_count = 12, sign.material_count = 2;
  const int32_t signMesh = mesh(sign);
  if (colors[0].texture < 0 || signMesh < 0) {
    sys->core->log("Sunset Circuit: no memory for its resources");
    return -1;
  }
  arc::frameRate(30);
  arc::font(ARC_FONT_SMALL);
  int distance = 320, lane = 0, speed = 80;
  bool reported = false;
  while (arc::running()) {
    arc::nextFrame();
    int steer = int(arc::held(ARC_BTN_RIGHT)) - int(arc::held(ARC_BTN_LEFT));
    bool braking = arc::held(ARC_BTN_B);
    speed += braking ? -6 : arc::held(ARC_BTN_A) ? 3 : (speed > 80 ? -1 : speed < 80);
    if (speed < 0) speed = 0;
    if (speed > 180) speed = 180;
    lane += steer * 2;
    if (lane < -38) lane = -38;
    if (lane > 38) lane = 38;
    distance = (distance + speed / 10) % 3840;
    track(signMesh, distance, lane);
    car(lane / 3, steer, braking);
    end();
    if (!reported) {  // the driver has its buffers after the first frame
      reported = true;
      ArcMemoryStats stats{};
      sys->memory->stats(&stats);
      char report[96];
      snprintf(report, sizeof report, "3D: game heap with the driver's buffers: %u internal, %u external bytes",
               unsigned(stats.internal.used), unsigned(stats.external.used));
      sys->core->log(report);
    }

    char kmh[16];
    snprintf(kmh, sizeof kmh, "%d KM/H", speed);
    arc::fillRect(4, 4, 45, 10, 0);
    arc::text(kmh, 7, 6, 254);
    arc::fillRect(4, 15, speed / 4, 2, 240);
    arc::endFrame();
  }
  return 0;
}

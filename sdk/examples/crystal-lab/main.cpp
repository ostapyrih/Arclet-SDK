// Crystal Lab: an imported mesh, a skinned pennant, sorted glass and two kinds of
// shadow, drawn by the console's 3D driver.
#include <arclet/arclet.h>
#include <arclet/r3d.h>
#include "crystal.h"

using namespace arc::r3d;

namespace {
constexpr uint16_t grid[] = {0x1b2c, 0x1b2c, 0x1b2c, 0x0a28,
                             0x1b2c, 0x2250, 0x2250, 0x0a28,
                             0x1b2c, 0x2250, 0x2250, 0x0a28,
                             0x0a28, 0x0a28, 0x0a28, 0x0a28};
constexpr Texture tiles{grid, 4, 4};
constexpr Vertex floorVerts[] = {
    {{-135,-30,42},0,0}, {{-135,-30,330},0,8192},
    {{135,-30,330},8192,8192}, {{135,-30,42},8192,0}};
constexpr Face planeFaces[] = {{0,1,2,0}, {0,2,3,0}};
Material floorMaterial[] = {{0}};
// A two-joint pennant: root pins the left edge, tip rotates the right.
constexpr Vertex flagBind[] = {
    {{0,-10,0},0,1024}, {{0,10,0},0,0},
    {{14,-10,0},512,1024}, {{14,10,0},512,0},
    {{30,-10,0},1024,1024}, {{30,10,0},1024,0}};
constexpr Face flagFaces[] = {{0,1,3,0},{0,3,2,0},{2,3,5,1},{2,5,4,1}};
constexpr Bone flagBones[] = {{-1,{}},{0,{{14,0,0}}}};
constexpr BoneWeights flagWeights[] = {
    {{0},{255}},{{0},{255}},{{0,1},{128,127}},{{0,1},{128,127}},{{1},{255}},{{1},{255}}};
constexpr Keyframe flutter[] = {
    {0,{{14,0,0},-35,-7,-12}}, {14,{{14,0,0},35,13,16}}, {28,{{14,0,0},-35,-7,-12}}};
constexpr Material pennant[] = {{0xfd10, ARC_SHADE_FLAT}, {0xfc4d, ARC_SHADE_FLAT}};
constexpr Vertex paneVerts[] = {{{-10,-9,0}},{{-10,9,0}},{{10,9,0}},{{10,-9,0}}};
constexpr Vertex mastVerts[] = {{{-1,-30,0}},{{-1,24,0}},{{1,24,0}},{{1,-30,0}}};
constexpr Material mastPaint[] = {{0x6bb2}};
constexpr Material glass[] = {{0xf833, ARC_SHADE_UNLIT, ARC_BLEND_ALPHA, ARC_CULL_NONE, 120},
                              {0x1edf, ARC_SHADE_UNLIT, ARC_BLEND_ALPHA, ARC_CULL_NONE, 128}};
constexpr Keyframe turn[] = {
    {0, {{0,4,139},-25,-8}}, {28, {{-5,16,136},55,12}},
    {56, {{0,4,139},135,8}}, {84, {{5,16,142},215,-12}},
    {112, {{0,4,139},335,-8}}};
constexpr uint16_t sky[] = {
    0x084b,0x106d,0x10ae,0x18cf,0x1930,0x1a30,0x2253,0x3a55,0x4a95,0x4a96,0x3a55,0x224e};

int32_t meshOf(const Vertex *v, uint16_t vc, const Face *f, uint16_t fc, const Material *m, uint16_t mc) {
  Mesh mesh{};
  mesh.vertices = v, mesh.faces = f, mesh.materials = m;
  mesh.vertex_count = vc, mesh.face_count = fc, mesh.material_count = mc;
  return arc::r3d::mesh(mesh);
}
}  // namespace

extern "C" int game_main(const ArcSys *sys) {
  if (!available() || !canvas()) {
    sys->core->log("Crystal Lab needs a colour display with the 3D driver");
    return 0;
  }
  arc::frameRate(30);
  arc::font(ARC_FONT_SMALL);
  floorMaterial[0].texture = texture(tiles);
  Texture smooth = crystal::texture0;
  smooth.flags = ARC_TEX3_BILINEAR;
  const int32_t crystalMesh = crystal::load(), bilinear = texture(smooth);
  Material crystalMat = crystal::materials[0];
  crystalMat.specular = 75;
  crystalMat.gloss = 24;
  const int32_t nearest = crystalMat.texture;
  Vertex flagOutput[6];
  SkinTransform flagMatrices[2];
  Mesh flagBase{};
  flagBase.vertices = flagBind, flagBase.vertex_count = 6;
  const int32_t floorMesh = meshOf(floorVerts, 4, planeFaces, 2, floorMaterial, 1);
  if (!skin({flagBones,2}, nullptr, flagBase, flagWeights, 6, {flagMatrices,2,flagOutput,6})) return -1;
  const int32_t flagMesh = meshOf(flagOutput, 6, flagFaces, 4, pennant, 2);
  const int32_t paneMesh = meshOf(paneVerts, 4, planeFaces, 2, glass, 2);
  const int32_t mastMesh = meshOf(mastVerts, 4, planeFaces, 2, mastPaint, 1);
  if (floorMesh < 0 || crystalMesh < 0 || flagMesh < 0 || paneMesh < 0 || mastMesh < 0 || bilinear < 0) {
    sys->core->log("Crystal Lab: could not register its meshes");
    return -1;
  }

  View view;
  view.camera = {{0,12,0},0,-6};
  view.light = {{-1,2,-2},230,80};
  view.horizon = 55;
  view.flags = ARC_VIEW3_SEE_THROUGH;  // the sky below is 2D
  Shadow map;
  map.resolution = 64, map.center = {0,0,145}, map.half_extent = 130, map.half_depth = 180;
  map.bias = 4, map.strength = 156, map.pcf = 1;
  Shadow floor;
  floor.kind = ARC_SHADOW3_PLANE, floor.plane_y = -30, floor.min_x = -135, floor.max_x = 135;
  floor.min_z = 42, floor.max_z = 330, floor.color = 0x090d, floor.strength = 255;
  bool filter = false, shadowMap = true;
  unsigned tick = 0;
  while (arc::running()) {
    arc::nextFrame();
    if (arc::pressed(ARC_BTN_A)) filter = !filter;
    if (arc::pressed(ARC_BTN_B)) shadowMap = !shadowMap;
    crystalMat.texture = filter ? bilinear : nearest;
    Draw crystalDraw;
    crystalDraw.material = &crystalMat;
    samplePose(turn, sizeof turn / sizeof *turn, tick, Playback::Loop, crystalDraw.pose);
    Pose waving[2]{};
    samplePose(flutter, sizeof flutter / sizeof *flutter, tick++, Playback::Loop, waving[1]);
    if (!skin({flagBones,2}, waving, flagBase, flagWeights, 6, {flagMatrices,2,flagOutput,6})) break;
    touch(flagMesh);

    for (int y = 0; y < height; y += 10) arc::fillRect(0, y, width, 10, color(sky[y/10]));
    arc::fillCircle(118, 32, 10, color(0xfeb7));
    begin(view);
    Draw floorDraw;
    floorDraw.flags = ARC_DRAW3_NO_SHADOW;  // the floor receives, but does not cast
    draw(floorMesh, floorDraw);
    draw(crystalMesh, crystalDraw);
    draw(flagMesh, Pose{{-67,14,126}});
    Draw pane;
    pane.pose = {{54,13,111},-18};
    pane.material = &glass[0];
    draw(paneMesh, pane);
    pane.pose = {{66,16,130},28};
    pane.material = &glass[1];
    draw(paneMesh, pane);
    draw(mastMesh, Pose{{-67,0,126}});
    shadow(shadowMap ? map : floor);
    Material glow{0x459f};
    glow.alpha = 104;
    glow.blend = ARC_BLEND_ADD;
    for (int i = 0; i < 4; ++i) {
      const auto x = int16_t((i & 1 ? -1 : 1)*(32 + i*6) + int(tick % 22));
      const auto y = int16_t(16 + (tick + i*13) % 35);
      const auto z = int16_t(108 + i*7);
      face({{x,y,z}}, {{int16_t(x+5),int16_t(y+9),z}}, {{int16_t(x+9),y,z}}, glow);
    }
    end();
    arc::fillRect(5, 5, 60, 12, 0);
    arc::text("CRYSTAL LAB", 8, 8, 254);
    arc::fillRect(5, 110, 150, 8, 0);
    arc::text(filter ? "A  BILINEAR" : "A  NEAREST", 9, 111, 254);
    arc::text(shadowMap ? "B  SHADOW MAP" : "B  FLOOR SHADOW", 76, 111, 254);
    arc::endFrame();
  }
  sys->core->log("Crystal Lab exited cleanly");
  return 0;
}

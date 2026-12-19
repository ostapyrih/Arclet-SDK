/* 3D (PLAN 2.7): the game describes what to draw, a render3d driver draws it.
 *
 * The driver is a separate signed module, installed and updated apart from the
 * OS: a software rasterizer on ESP32 boards, a GPU driver on a board with one.
 * The OS loads it next to a game that lists the "3d" feature. Check
 * caps()->render3d first: 0 means no 3D here, and every r3d_* call then returns
 * ARC_GFX_EUNSUPPORTED (r3d_pick returns 0).
 *
 * Coordinates are signed integer units: +X right, +Y up, +Z forward. Angles are
 * degrees; a pose applies roll, pitch, yaw, then translation, and the camera
 * applies the inverse of its pose. Colours are RGB565. The view is 160 x 120
 * pixels with a 96-pixel focal length; near plane 8, far plane 4096.
 *
 * A frame: r3d_begin, then r3d_draw / r3d_face (opaque faces are drawn at once,
 * translucent ones are kept), r3d_shadow after the opaque geometry, r3d_effect,
 * and r3d_end, which draws the translucent faces back to front, applies the
 * effects and draws the view into the canvas at x, y. 2D drawn after r3d_end
 * (a HUD) lands on top. All calls on the game task.
 */
#ifndef ARCLET_RENDER3D_H
#define ARCLET_RENDER3D_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#define ARC_R3D_DEFAULT(...) = __VA_ARGS__ /* C++ gets these defaults; C code sets the fields */
#else
#define ARC_R3D_DEFAULT(...)
#endif

#define ARC_R3D_VERSION 1 /* the render3d interface; caps()->render3d */
#define ARC_R3D_WIDTH 160
#define ARC_R3D_HEIGHT 120
#define ARC_R3D_HANDLES 128 /* textures and meshes registered at once */
#define ARC_R3D_DRAWS 128   /* r3d_draw calls in one frame */

typedef struct ArcPoint3 { int16_t x, y, z; } ArcPoint3;
typedef struct ArcPose3 {
  ArcPoint3 position ARC_R3D_DEFAULT({});
  int16_t yaw ARC_R3D_DEFAULT(0), pitch ARC_R3D_DEFAULT(0), roll ARC_R3D_DEFAULT(0);
} ArcPose3;
typedef struct ArcVertex3 {
  ArcPoint3 position ARC_R3D_DEFAULT({});
  int16_t u ARC_R3D_DEFAULT(0), v ARC_R3D_DEFAULT(0); /* 0..1024 = one repeat, origin top left */
  ArcPoint3 normal ARC_R3D_DEFAULT({});               /* zero: the face normal */
} ArcVertex3;

/* A texture: w x h RGB565 pixels, row by row. The pixels are read while the
   texture is registered: call r3d_touch after changing them. */
enum { ARC_TEX3_BILINEAR = 1, ARC_TEX3_CLAMP = 2, ARC_TEX3_COLOR_KEY = 4 }; /* a colour key needs nearest */
typedef struct ArcTexture3 {
  const uint16_t *pixels;
  uint16_t w, h;                   /* 1..1024 */
  uint16_t flags ARC_R3D_DEFAULT(0); /* ARC_TEX3_* */
  uint16_t key ARC_R3D_DEFAULT(0);   /* ARC_TEX3_COLOR_KEY: pixels of this colour are not drawn */
} ArcTexture3;

enum { ARC_SHADE_UNLIT = 0, ARC_SHADE_FLAT = 1, ARC_SHADE_GOURAUD = 2, ARC_SHADE_PHONG = 3 };
enum { ARC_BLEND_ALPHA = 0, ARC_BLEND_ADD = 1 };
enum { ARC_CULL_NONE = 0, ARC_CULL_BACK = 1, ARC_CULL_FRONT = 2 };
typedef struct ArcMaterial3 {
  uint16_t color ARC_R3D_DEFAULT(0xffff); /* without a texture */
  uint8_t shading ARC_R3D_DEFAULT(0);     /* ARC_SHADE_* */
  uint8_t blend ARC_R3D_DEFAULT(0);       /* ARC_BLEND_*; ADD or alpha < 255 is translucent */
  uint8_t cull ARC_R3D_DEFAULT(0);        /* ARC_CULL_* */
  uint8_t alpha ARC_R3D_DEFAULT(255);     /* 0 = invisible, 255 = opaque */
  uint8_t affine ARC_R3D_DEFAULT(0);      /* 1 = texture without perspective correction (faster) */
  uint8_t specular ARC_R3D_DEFAULT(0);    /* ARC_SHADE_PHONG highlight */
  uint8_t gloss ARC_R3D_DEFAULT(0);
  uint8_t reserved ARC_R3D_DEFAULT(0);
  int16_t depth_bias ARC_R3D_DEFAULT(0);  /* negative = closer */
  int32_t texture ARC_R3D_DEFAULT(0);     /* r3d_texture handle, 0 = none */
} ArcMaterial3;

typedef struct ArcFace3 { uint16_t a, b, c, material; } ArcFace3;
/* A mesh. Its arrays are read while it is registered: call r3d_touch after
   changing them (skinned vertices, for example). */
typedef struct ArcMesh3 {
  const ArcVertex3 *vertices;
  const ArcFace3 *faces;
  const ArcMaterial3 *materials;
  uint16_t vertex_count, face_count, material_count;
  uint16_t reserved ARC_R3D_DEFAULT(0);
} ArcMesh3;

typedef struct ArcLight3 {
  ArcPoint3 direction ARC_R3D_DEFAULT({-1, 2, -2}); /* towards the light */
  uint8_t intensity ARC_R3D_DEFAULT(192);
  uint8_t ambient ARC_R3D_DEFAULT(64);
} ArcLight3;

/* ARC_VIEW3_SEE_THROUGH: where no geometry was drawn, r3d_end leaves the canvas
   as it is, so a sky or a picture drawn there in 2D stays behind the 3D view.
   Translucent faces over such places blend with `clear`. */
enum { ARC_VIEW3_WIREFRAME = 1, ARC_VIEW3_SEE_THROUGH = 2 };
typedef struct ArcView3 {
  ArcPose3 camera ARC_R3D_DEFAULT({});
  ArcLight3 light ARC_R3D_DEFAULT({});
  uint16_t clear ARC_R3D_DEFAULT(0);   /* background colour */
  int16_t horizon ARC_R3D_DEFAULT(60); /* screen row of the optical centre */
  uint32_t flags ARC_R3D_DEFAULT(0);   /* ARC_VIEW3_* */
} ArcView3;

enum { ARC_DRAW3_NO_SHADOW = 1 };
typedef struct ArcDraw3 {
  ArcPose3 pose ARC_R3D_DEFAULT({});
  const ArcMaterial3 *material ARC_R3D_DEFAULT(NULL); /* for every face, or NULL; read until r3d_end */
  const ArcVertex3 *morph ARC_R3D_DEFAULT(NULL);      /* target per vertex, or NULL; read until r3d_end */
  uint8_t morph_weight ARC_R3D_DEFAULT(0);            /* 0..255 */
  uint8_t flags ARC_R3D_DEFAULT(0);                   /* ARC_DRAW3_* */
  uint16_t reserved ARC_R3D_DEFAULT(0);
  uint32_t tag ARC_R3D_DEFAULT(0);                    /* what r3d_pick answers, 0 = none */
} ArcDraw3;

/* Shadows from the frame's draws. MAP: a shadow map over a bounded volume that
   darkens what is already drawn. PLANE: shapes projected onto a floor. */
enum { ARC_SHADOW3_MAP = 1, ARC_SHADOW3_PLANE = 2 };
typedef struct ArcShadow3 {
  uint8_t kind ARC_R3D_DEFAULT(ARC_SHADOW3_MAP);
  uint8_t strength ARC_R3D_DEFAULT(112);     /* MAP: 255 = black. PLANE: opacity */
  uint8_t resolution ARC_R3D_DEFAULT(64);    /* MAP: 16..128 cells a side */
  uint8_t pcf ARC_R3D_DEFAULT(0);            /* MAP: 1 = softer edges */
  ArcPoint3 center ARC_R3D_DEFAULT({});      /* MAP: middle of the volume */
  uint16_t half_extent ARC_R3D_DEFAULT(128); /* MAP: across the light */
  uint16_t half_depth ARC_R3D_DEFAULT(128);  /* MAP: along the light */
  uint16_t bias ARC_R3D_DEFAULT(2);          /* MAP: world units */
  int16_t plane_y ARC_R3D_DEFAULT(0);        /* PLANE: floor height and bounds */
  int16_t min_x ARC_R3D_DEFAULT(0), max_x ARC_R3D_DEFAULT(0);
  int16_t min_z ARC_R3D_DEFAULT(0), max_z ARC_R3D_DEFAULT(0);
  uint16_t color ARC_R3D_DEFAULT(0);         /* PLANE */
} ArcShadow3;

/* Effects on the view by name, applied at r3d_end in the order asked; strength
   0 skips one. caps()->effects3d has bit (1 << ARC_FX3_*) for each the driver draws. */
enum {
  ARC_FX3_CEL = 1,       /* fewer colour levels */
  ARC_FX3_CHROMATIC = 2, /* colour fringes */
  ARC_FX3_ANTIALIAS = 3, /* smoother edges */
  ARC_FX3_BLOOM = 4,     /* glow round bright pixels */
  ARC_FX3_MOTION = 5,    /* blend with the previous frame */
};
#define ARC_R3D_EFFECTS 8 /* effects asked in one frame */

/* ---- for driver authors: what a render3d driver module provides ----
   A driver is a package of kind "driver" whose entry is
   `const ArcRender3d *arc_driver_main(const ArcDriverHost *host)`. The OS calls
   it once after loading; it keeps host and returns its table, nothing else.
   The table's functions run on the game task inside the r3d_* calls, with the
   same arguments and results. They allocate through host->sys->memory_* (the
   game's budget) and draw through host->sys. close() runs when the game exits. */
struct SystemApi;
typedef struct ArcDriverHost {
  uint16_t size, version; /* sizeof(ArcDriverHost), ARC_R3D_VERSION */
  const struct SystemApi *sys;
} ArcDriverHost;

typedef struct ArcRender3d {
  uint16_t size, version; /* sizeof(ArcRender3d), ARC_R3D_VERSION */
  uint16_t effects;       /* bit (1 << ARC_FX3_*) for each effect it draws */
  uint16_t reserved;
  void (*close)(void);
  int32_t (*texture)(const ArcTexture3 *t);
  int32_t (*mesh)(const ArcMesh3 *m);
  void (*touch)(int32_t handle);
  void (*release)(int32_t handle);
  int32_t (*begin)(const ArcView3 *view);
  int32_t (*draw)(int32_t mesh, const ArcDraw3 *d);
  int32_t (*face)(const ArcVertex3 *v, const ArcMaterial3 *m);
  int32_t (*shadow)(const ArcShadow3 *s);
  int32_t (*effect)(uint32_t effect, uint32_t strength);
  int32_t (*end)(int x, int y);
  uint32_t (*pick)(int x, int y);
} ArcRender3d;
typedef const ArcRender3d *(*ArcDriverMain)(const ArcDriverHost *host);

#ifdef __cplusplus
}
#endif
#endif

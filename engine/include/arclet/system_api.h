/* SystemApi: the only way a game module talks to Arclet OS.
 *
 * Pre-release: the ABI is not frozen. Until Arclet 1.0 any change may break
 * games, which are rebuilt together with the system; the loader only accepts
 * modules built against exactly this ABI. Compatibility rules (functions only
 * appended, MAJOR/MINOR checks) start with 1.0.
 *
 * Plain C so that games can be written in C or C++.
 */
#ifndef ARCLET_SYSTEM_API_H
#define ARCLET_SYSTEM_API_H

#include <stdint.h>
#include <arclet/local.h>
#include <arclet/memory.h>
#include <arclet/render3d.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ARCLET_ABI_MAJOR 0
#define ARCLET_ABI_MINOR 3 /* pre-release */

/* Virtual buttons (same bits as the system Input Manager). Which ones exist
   depends on the device and connected gamepads: see caps() */
enum {
  ARC_BTN_UP = 1 << 0,
  ARC_BTN_DOWN = 1 << 1,
  ARC_BTN_LEFT = 1 << 2,
  ARC_BTN_RIGHT = 1 << 3,
  ARC_BTN_A = 1 << 4,
  ARC_BTN_B = 1 << 5,
  /* the full set (Arclet H1, gamepads) */
  ARC_BTN_X = 1 << 6,
  ARC_BTN_Y = 1 << 7,
  ARC_BTN_L1 = 1 << 8,
  ARC_BTN_R1 = 1 << 9,
  ARC_BTN_L2 = 1 << 10,
  ARC_BTN_R2 = 1 << 11,
  ARC_BTN_START = 1 << 12,
  ARC_BTN_SELECT = 1 << 13,
  ARC_BTN_L3 = 1 << 14, /* stick presses */
  ARC_BTN_R3 = 1 << 15,
};
#define ARC_BTN_DPAD (ARC_BTN_UP | ARC_BTN_DOWN | ARC_BTN_LEFT | ARC_BTN_RIGHT)
#define ARC_BTN_CORE (ARC_BTN_DPAD | ARC_BTN_A | ARC_BTN_B) /* Arduboy-class devices */

/* Tones */
#define ARC_TONES_END 0x8000
#define ARC_TONES_REPEAT 0x8001
#define ARC_TONE_HIGH_VOLUME 0x8000 /* bit 15 of a frequency */

/* ---------------- Engine API data ----------------
   All structs below may live in the game's constant data (the converter in
   sdk/tools/arcasset.py generates them). Colours are palette indexes.

   The frame API (PLAN 2.7): the game describes what to draw and the board's
   render backend draws it, in software or on a GPU. Images and fonts are
   resources: register one once and draw it by handle. The game never reads
   the finished frame; pixels it wants to compute or read back live in a
   surface of its own, which it then draws like any other image. */

/* Graphics modes for gfx_begin(). */
enum {
  ARC_GFX_COLOR16 = 1,  /* 160x120, 16 colours (4 bpp, 9.6 KB per buffer) */
  ARC_GFX_COLOR256 = 2, /* 160x120, 256 colours (8 bpp, 19.2 KB per buffer) */
  ARC_GFX_MONO = 3,     /* 128x64, 16 colours shown as black/white with dithering */
};
enum { ARC_DISPLAY_MONO = 1, ARC_DISPLAY_COLOR = 2 }; /* display_class() */

#define ARC_FLIP_X 1u
#define ARC_FLIP_Y 2u
#define ARC_NO_COLOR 0xFFu /* transparent index / empty tile */
#define ARC_RGB565_KEY 0xF81Fu /* see-through in a keyed RGB565 surface (magenta) */

/* Image data. Register it with gfx_image() and keep it unchanged until the
   game exits; the backend may copy it into its own memory. */
typedef struct ArcSprite {
  uint16_t w, h;       /* size of one frame */
  uint8_t bpp;         /* 4 (two pixels per byte, high nibble first) or 8 */
  uint8_t transparent; /* palette index drawn as see-through, or ARC_NO_COLOR */
  uint16_t frames;
  const uint8_t *data; /* frames * h rows; a row is w (8 bpp) or (w+1)/2 (4 bpp) bytes */
} ArcSprite;

/* A map of tiles; the tiles are the frames of an image passed to gfx_tilemap(). */
typedef struct ArcTilemap {
  uint16_t cols, rows;
  uint16_t tile_w, tile_h; /* must equal the tile image's frame size */
  const uint8_t *map;      /* cols*rows tile numbers, row by row; ARC_NO_COLOR = empty */
} ArcTilemap;

/* Resource handles are > 0. Errors: */
enum { ARC_GFX_EINVAL = -1, ARC_GFX_EFULL = -2, ARC_GFX_ENOMEM = -3, ARC_GFX_EUNSUPPORTED = -4 };
#define ARC_GFX_IMAGES 64 /* images and surfaces registered at once */
#define ARC_GFX_FONTS 8   /* fonts, the three built-in ones included */

/* Pixel formats of a game surface. */
enum {
  ARC_PIXELS_INDEX4 = 4,  /* palette indexes, two per byte, high nibble first */
  ARC_PIXELS_INDEX8 = 8,  /* palette indexes */
  ARC_PIXELS_RGB565 = 16, /* colours, mapped to the nearest palette entry; no transparency, no remap */
};

/* Whole-frame effects, by name. The backend applies those it can; caps()->effects
   has bit (1 << ARC_FX_*) for each. strength 0 turns an effect off. */
enum {
  ARC_FX_SCANLINES = 1, /* darken every other panel line; strength = darkness 1..255 */
  ARC_FX_PIXELATE = 2,  /* show the frame in blocks; strength = block size 2..16 */
};

/* Bitmap font. Glyphs are 1 bpp, rows top to bottom, each row (w+7)/8 bytes,
   most significant bit = leftmost pixel. */
typedef struct ArcFont {
  uint8_t w, h;              /* cell size */
  uint8_t spacing;           /* pixels between glyphs */
  uint8_t line_gap;          /* extra pixels between lines */
  uint16_t count;
  const uint16_t *codepoints; /* sorted ascending, count entries */
  const uint8_t *advance;    /* per glyph width in pixels, or NULL = fixed w */
  const uint8_t *bitmaps;    /* count glyphs */
} ArcFont;
enum { ARC_FONT_SMALL = 1, ARC_FONT_MAIN = 2, ARC_FONT_LARGE = 3 }; /* built-in font handles: 4x6, 5x7, 8x16 */
enum { ARC_ALIGN_LEFT = 0, ARC_ALIGN_CENTER = 1, ARC_ALIGN_RIGHT = 2 };

/* Localised strings: strings[lang * count + id]; NULL = not translated (falls back to English). */
enum { ARC_LANG_EN = 0, ARC_LANG_UK = 1, ARC_LANG_COUNT = 2 };
typedef struct ArcStrings {
  uint16_t count;
  const char *const *strings;
} ArcStrings;

/* Sound: 4 channels. Waves: */
enum { ARC_WAVE_SQUARE = 0, ARC_WAVE_TRIANGLE = 1, ARC_WAVE_NOISE = 2, ARC_WAVE_SAMPLE = 3 };
#define ARC_SND_CHANNELS 4
typedef struct ArcSample {
  const int8_t *pcm;
  uint32_t length;   /* samples */
  uint16_t rate;     /* Hz */
  uint8_t loop;
  uint8_t reserved;
} ArcSample;
/* Tracker song: rows * channels cells of 2 bytes {note, volume_wave}.
   note: 0 = keep, 1 = note off, 12..127 = MIDI note (60 = C4).
   volume_wave: high nibble volume 0..15, low nibble wave (ARC_WAVE_*; SAMPLE uses samples[ch]). */
typedef struct ArcSong {
  uint8_t channels;      /* 1..4, channel 0 first */
  uint8_t loop;          /* 1 = repeat from loop_row */
  uint16_t row_ms;       /* tempo */
  uint16_t rows;
  uint16_t loop_row;
  const uint8_t *cells;
  const ArcSample *const *samples; /* per channel, may be NULL */
} ArcSong;

enum { ARC_EVENT_NONE = 0, ARC_EVENT_PAUSE = 1, ARC_EVENT_RESUME = 2, ARC_EVENT_EXIT = 3 };
enum { ARC_INPUT_BUTTONS = 1, ARC_INPUT_GAMEPAD = 2 }; /* input_sources() bits */

/* Saves */
enum { ARC_SAVE_ENOGAME = -1, ARC_SAVE_EBADNAME = -2 };
enum { ARC_SAVE_EIO = -4, ARC_SAVE_ENOTFOUND = -5, ARC_SAVE_EBUSY = -6, ARC_SAVE_EINVAL = -7 };
#define ARC_SAVE_NAME_MAX 32
typedef struct {
  char name[ARC_SAVE_NAME_MAX + 1];
  uint32_t size;
} ArcSaveEntry;

/* What this device can do right now. Buttons and axes include
   connected gamepads, so they can change while the game runs. */
enum { ARC_CAP_NET = 1 << 0, ARC_CAP_SD = 1 << 1, ARC_CAP_BLE = 1 << 2, ARC_CAP_PSRAM = 1 << 3, ARC_CAP_RUMBLE = 1 << 4,
       ARC_CAP_ARCLET_NETWORK = 1 << 5, ARC_CAP_ACHIEVEMENTS = 1 << 6, ARC_CAP_LOCAL = 1 << 7, ARC_CAP_MATCH = 1 << 8, ARC_CAP_SESSIONS = 1 << 9,
       ARC_CAP_GAME_MEMORY = 1 << 10, ARC_CAP_PACKAGE_RESOURCES = 1 << 11, ARC_CAP_NAMED_SAVES = 1 << 12, ARC_CAP_CLOUD_DATABASE = 1 << 13 };
enum { ARC_RENDER_SOFTWARE = 1, ARC_RENDER_GPU = 2 }; /* ArcCaps::render */
typedef struct ArcCaps {
  uint16_t size;           /* sizeof(ArcCaps): size of this struct */
  uint8_t display_class;   /* ARC_DISPLAY_* */
  uint8_t audio;           /* 0 none, 1 one square voice (piezo), 4 = full mixer */
  uint16_t display_w, display_h;
  uint32_t buttons;        /* ARC_BTN_* that can be pressed */
  uint8_t axes;            /* analog axes: 0, 2 or 4 */
  uint8_t arch;            /* ARC_ARCH_* */
  uint16_t flags;          /* ARC_CAP_* */
  uint32_t ram_free;       /* largest free block of internal RAM */
  uint32_t psram_free;
  uint8_t render;          /* ARC_RENDER_*: how this board draws frames */
  uint8_t images;          /* images that can be registered at once */
  uint16_t effects;        /* bit (1 << ARC_FX_*) for each effect this board shows */
  uint8_t render3d;        /* ARC_R3D_VERSION of the loaded 3D driver; 0 = no 3D (render3d.h) */
  uint8_t reserved;
  uint16_t effects3d;      /* bit (1 << ARC_FX3_*) for each 3D effect the driver draws */
  uint32_t hardware;       /* ARC_HW_* present now (arc_format.h): soldered on or connected */
} ArcCaps;

/* Online (spec 7.4): only for games that list "net" in game.json (requires or uses),
   only to the hosts listed in game.json "net": {"hosts": [...]}, and only after the
   player allowed it on the first start. */
enum { ARC_NET_OFF = 0, ARC_NET_CONNECTING = 1, ARC_NET_ONLINE = 2, ARC_NET_DENIED = 3 }; /* net_status() */
enum {
  ARC_NET_EDENIED = -1,  /* no permission, or the game does not use "net" */
  ARC_NET_EOFFLINE = -2, /* no Wi-Fi */
  ARC_NET_EHOST = -3,    /* not https://, or a host the game did not list */
  ARC_NET_ETOOBIG = -4,  /* the answer does not fit the buffer */
  ARC_NET_EFAIL = -5,    /* the request failed (see *status) */
};
#define ARC_CONTENT_QUOTA (256u * 1024u) /* bytes of downloaded content per game */
enum { ARC_CONTENT_EBADNAME = -1, ARC_CONTENT_EQUOTA = -2, ARC_CONTENT_EIO = -3 };

typedef struct SystemApi {
  uint16_t abi_major;
  uint16_t abi_minor;

  /* time */
  uint32_t (*millis)(void);
  void (*delay_ms)(uint32_t ms);

  /* input: call input_update() once per frame, then read the snapshot */
  void (*input_update)(void);
  uint16_t (*buttons_held)(void);
  uint16_t (*buttons_pressed)(void);

  /* display: 128x64 mono frame, Arduboy layout (8 vertical px per byte, 1024 bytes).
     Blocks only until the previous frame has been picked up. */
  void (*present_mono)(const uint8_t *frame);

  /* true once the player asked to leave (HOME). The game should return from game_main. */
  int (*should_exit)(void);

  /* debug log to the serial console */
  void (*log)(const char *msg);

  uint32_t (*micros)(void);
  uint32_t (*random32)(void);  /* hardware RNG */

  /* --- tones: one square-wave voice on mixer channel 0 (Arduboy style) --- */
  /* play hz for ms milliseconds (ms 0 = until stopped); hz 0 = silence */
  void (*tone)(uint32_t hz, uint32_t ms);
  /* play a sequence {hz, ms}, ..., ARC_TONES_END or ARC_TONES_REPEAT
     (ArduboyTones format). Read while playing: keep it valid until it ends. */
  void (*tone_sequence)(const uint16_t *seq);
  void (*tone_stop)(void);
  int (*tone_playing)(void);

  /* ===== Engine API (spec 4.4) ===== */
  /* --- system --- */
  const char *(*system_version)(void);
  uint32_t (*display_class)(void);       /* ARC_DISPLAY_* */
  int (*battery_percent)(void);          /* -1 = unknown */
  void (*rumble)(uint32_t ms);           /* gamepad vibration, if any */
  void (*exit_to_launcher)(void);        /* should_exit() turns true; return from game_main */
  int (*poll_event)(void);               /* ARC_EVENT_*; EXIT = save now, then return */
  int (*language)(void);                 /* ARC_LANG_* chosen in system settings */

  /* --- time and frame loop --- */
  void (*set_frame_rate)(uint32_t fps);  /* default 30 */
  /* Waits and updates input. Returns actual ms since the previous frame,
     or one nominal period on the first frame. */
  uint32_t (*next_frame)(void);
  uint32_t (*frame_count)(void);

  /* --- input (updated by next_frame() or input_update()) --- */
  uint16_t (*buttons_released)(void);
  uint16_t (*button_frames)(uint32_t button);  /* frames the button has been held, 0 = up */
  void (*set_repeat)(uint32_t delay_ms, uint32_t rate_ms); /* 0 = no auto-repeat */
  uint16_t (*buttons_repeat)(void);      /* pressed this frame, or auto-repeated */
  uint32_t (*input_sources)(void);       /* ARC_INPUT_* bits */
  int16_t (*stick)(uint32_t axis);       /* 0 lx, 1 ly, 2 rx, 3 ry: -32767..32767, y negative = up; 0 without a stick */

  /* --- graphics: the frame of an indexed-colour canvas --- */
  int (*gfx_begin)(uint32_t mode);       /* ARC_GFX_*; 0 = ok, <0 = no memory / unsupported */
  int (*gfx_width)(void);
  int (*gfx_height)(void);
  void (*gfx_palette)(uint32_t first, uint32_t count, const uint16_t *rgb565);
  void (*gfx_mono_map)(const uint8_t *levels); /* per colour 0..16 brightness for mono; NULL = by luminance */
  void (*gfx_remap)(uint32_t from, uint32_t to); /* draw `from` as `to` from now on (from==to resets) */
  void (*gfx_camera)(int x, int y);       /* offset for images and tilemaps (world coordinates) */
  void (*gfx_clip)(int x, int y, int w, int h); /* w <= 0 = whole canvas */
  void (*gfx_clear)(uint32_t color);
  void (*gfx_pixel)(int x, int y, uint32_t color);
  void (*gfx_line)(int x0, int y0, int x1, int y1, uint32_t color);
  void (*gfx_rect)(int x, int y, int w, int h, uint32_t color);
  void (*gfx_fill_rect)(int x, int y, int w, int h, uint32_t color);
  void (*gfx_circle)(int x, int y, int r, uint32_t color);
  void (*gfx_fill_circle)(int x, int y, int r, uint32_t color);
  /* Resources. gfx_image registers image data and returns its handle; the same
     data returns the same handle, so calling it again is cheap but not free. */
  int32_t (*gfx_image)(const ArcSprite *s);
  /* A surface: w x h pixels of ARC_PIXELS_* in the game's memory budget, for
     pixels the game computes or reads. *pixels gets the memory (rows of w
     pixels, w*bpp/8 bytes rounded up). Call gfx_touch() after changing it;
     draws use the contents as they are at gfx_touch(). Returns an image handle.
     An RGB565 surface with transparent != ARC_NO_COLOR does not draw pixels
     of the colour ARC_RGB565_KEY. */
  int32_t (*gfx_surface)(uint32_t w, uint32_t h, uint32_t format, uint32_t transparent, uint8_t **pixels);
  void (*gfx_touch)(int32_t image);
  void (*gfx_release)(int32_t image);    /* forget an image; frees a surface's memory */
  void (*gfx_draw)(int32_t image, uint32_t frame, int x, int y, uint32_t flags); /* world coords */
  void (*gfx_tilemap)(int32_t tiles, const ArcTilemap *m, int x, int y); /* map origin in world coords */
  /* Effects by name, for the whole frame from now on: 0, or ARC_GFX_EUNSUPPORTED. */
  int32_t (*gfx_effect)(uint32_t effect, uint32_t strength);
  /* What is under a point. Images, filled rectangles and filled circles drawn
     after gfx_tag(t) carry t (0 = none) until the next gfx_tag. gfx_pick
     returns the tag of the topmost one covering canvas point x, y in the last
     shown frame (a transparent image pixel does not cover), or 0. */
  void (*gfx_tag)(uint32_t tag);
  uint32_t (*gfx_pick)(int x, int y);
  void (*gfx_end_frame)(void);           /* show the frame; waits if the display is still busy */

  /* --- 3D (arclet/render3d.h): a driver draws it; check caps()->render3d --- */
  int32_t (*r3d_texture)(const ArcTexture3 *t); /* register; returns a handle, or ARC_GFX_E* */
  int32_t (*r3d_mesh)(const ArcMesh3 *m);       /* register; returns a handle, or ARC_GFX_E* */
  void (*r3d_touch)(int32_t handle);            /* its data changed */
  void (*r3d_release)(int32_t handle);
  int32_t (*r3d_begin)(const ArcView3 *view);   /* start a 3D frame; 0 or ARC_GFX_E* */
  int32_t (*r3d_draw)(int32_t mesh, const ArcDraw3 *d);
  int32_t (*r3d_face)(const ArcVertex3 *v, const ArcMaterial3 *m); /* one triangle, v[3], camera space */
  int32_t (*r3d_shadow)(const ArcShadow3 *s);
  int32_t (*r3d_effect)(uint32_t effect, uint32_t strength); /* ARC_FX3_* at r3d_end */
  int32_t (*r3d_end)(int x, int y);             /* draw the view into the canvas at x, y */
  /* The tag of the nearest draw that covers canvas point x, y in the last
     ended 3D frame, or 0 (nothing tagged there, or something untagged in front). */
  uint32_t (*r3d_pick)(int x, int y);

  /* --- text (UTF-8) --- */
  int32_t (*gfx_font)(const ArcFont *f);  /* register a font; returns its handle */
  const ArcFont *(*font_data)(int32_t font); /* the font's metrics and glyphs; NULL = no such font */
  void (*text_font)(int32_t font);       /* handle from gfx_font or ARC_FONT_* */
  int (*text_draw)(const char *utf8, int x, int y, uint32_t color, uint32_t align); /* returns width */
  int (*text_width)(const char *utf8);
  int (*text_box)(const char *utf8, int x, int y, int w, uint32_t color, uint32_t align); /* wraps; returns height */
  const char *(*tr)(const ArcStrings *t, uint32_t id); /* string in the system language, English fallback */

  /* --- sound mixer (4 channels; a piezo plays channel 0 only) --- */
  void (*snd_note)(uint32_t ch, uint32_t wave, uint32_t hz, uint32_t volume, uint32_t ms); /* volume 0..15, ms 0 = hold */
  void (*snd_sample)(uint32_t ch, const ArcSample *s, uint32_t volume);
  void (*snd_stop)(uint32_t ch);
  void (*music_play)(const ArcSong *song);
  void (*music_stop)(void);
  int (*music_playing)(void);

  /* --- capabilities (spec 3.5) --- */
  const ArcCaps *(*caps)(void);

  /* --- online (spec 7.4) --- */
  int (*net_status)(void);               /* ARC_NET_* */
  uint32_t (*time_unix)(void);           /* UTC seconds from the network; 0 = not known yet */
  /* HTTPS GET into buf. Blocks (up to ~20 s; draw a "loading" frame first). Returns the
     body's length, or ARC_NET_E*. *status (may be NULL) gets the HTTP status. */
  int32_t (*http_get)(const char *url, void *buf, uint32_t size, int32_t *status);
  /* Extra content the game downloaded (levels, pictures): files of its own on the games
     volume, ARC_CONTENT_QUOTA bytes in all, deleted with the game. Names: 1..24 of
     [a-z0-9_.-]. Results: bytes, 0 = no such file, or ARC_CONTENT_E*. */
  int32_t (*content_save)(const char *name, const void *data, uint32_t size);
  int32_t (*content_load)(const char *name, uint32_t offset, void *buf, uint32_t size);
  int32_t (*content_size)(const char *name);
  int32_t (*content_erase)(const char *name);

  /* --- system apps --- */
  /* The privileged ArcSystemApi (arclet/system_app.h) for a trusted system app; NULL for a game. */
  const void *(*system_app)(void);
  int32_t (*achievement)(const char *code, const char *title, uint32_t goal, uint32_t progress);
  int32_t (*local)(int32_t operation, uint32_t argument, ArcLocal *info);

  /* Check ARC_CAP_GAME_MEMORY before using these entries. Game-task only.
     prefer_external requests PSRAM with internal RAM fallback. Blocks are
     freed at game exit. Pass only blocks from these functions to free/resize. */
  void *(*memory_alloc)(size_t bytes, int prefer_external);
  void *(*memory_resize)(void *ptr, size_t bytes, int prefer_external);
  void (*memory_free)(void *ptr);
  void (*memory_stats)(ArcMemoryStats *stats);

  /* Check ARC_CAP_PACKAGE_RESOURCES before using these entries. Game-task only.
     Reads return bytes copied (0 at end), or -1 on failure. map returns NULL
     when unavailable. The read-only view lasts until the game exits. */
  uint32_t (*resource_size)(void);
  int32_t (*resource_read)(uint32_t offset, void *buf, uint32_t size);
  const uint8_t *(*resource_map)(void);

  /* Check ARC_CAP_NAMED_SAVES. Game-task only; names are 1..32 bytes.
     Read returns bytes (0 at EOF); list returns 1 for an entry or 0 at end.
     Enumerate from index 0 without modifying the saves between calls.
     Delete returns 1 if removed, or 0 if absent.
     Begin, commit and abort return 0 on success; append returns bytes written.
     One unpublished write per game session. Begin declares the exact length.
     Failed writes and game exit discard unfinished data. */
  int32_t (*named_save_read)(const char *name, uint32_t offset, void *buf, uint32_t size);
  int32_t (*named_save_list)(uint32_t index, ArcSaveEntry *entry);
  int32_t (*named_save_delete)(const char *name);
  int32_t (*named_save_begin)(const char *name, uint32_t size);
  int32_t (*named_save_append)(const void *buf, uint32_t size);
  int32_t (*named_save_finish)(int commit);
} SystemApi;

/* Convenience for small saves. For large saves, append in chunks. */
static inline int32_t arc_save_write(const SystemApi *sys, const char *name, const void *buf, uint32_t size) {
  if (!(sys->caps()->flags & ARC_CAP_NAMED_SAVES)) return ARC_SAVE_EIO;
  int32_t result = sys->named_save_begin(name, size);
  if (result < 0) return result;
  result = sys->named_save_append(buf, size);
  if (result < 0) {
    sys->named_save_finish(0);
    return result;
  }
  return sys->named_save_finish(1);
}

/* No new table entries, so games can also query older firmware. */
enum { ARC_NETWORK_UNAVAILABLE = 4 };
static inline int arc_network_status(const SystemApi *sys) {
  int state = sys->net_status();
  if (state != ARC_NET_ONLINE) return state;
  return (sys->caps()->flags & ARC_CAP_ARCLET_NETWORK) ? state : ARC_NETWORK_UNAVAILABLE;
}

/* Every module exports exactly this entry point. Return value is the exit code. */
typedef int (*GameMainFn)(const SystemApi *sys);

#ifdef __cplusplus
}
#endif

#endif /* ARCLET_SYSTEM_API_H */

/* The interfaces of Arclet native ABI 1.0 (abi.h says how a module gets them).
 *
 * Each ArcXxxApi below is one interface table: an ArcInterface header, then its
 * functions. Within a major, a minor only appends functions; see abi.h.
 * At the end, ArcSys gathers the functions of every interface the module got into
 * one struct for convenience: it is SDK code compiled into the module, not ABI.
 *
 * Plain C so that games can be written in C or C++.
 */
#ifndef ARCLET_SYSTEM_API_H
#define ARCLET_SYSTEM_API_H

#include <stdint.h>
#include <arclet/abi.h>
#include <arclet/database_abi.h>
#include <arclet/local.h>
#include <arclet/memory.h>
#include <arclet/render3d.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ================= input ================= */

/* Physical buttons, by position. Which exist depends on the device and connected
   gamepads (ArcInputInfo). Games work with actions (SDK arclet.h: confirm, back,
   move and their own) rather than with particular buttons. */
enum {
  ARC_BTN_UP = 1 << 0,
  ARC_BTN_DOWN = 1 << 1,
  ARC_BTN_LEFT = 1 << 2,
  ARC_BTN_RIGHT = 1 << 3,
  ARC_BTN_A = 1 << 4,  /* the primary face button */
  ARC_BTN_B = 1 << 5,  /* the secondary face button */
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

/* Actions a package needs or uses (manifest). confirm: A or a pointer tap.
   back: B. move: the d-pad, a stick or the pointer. */
enum { ARC_ACTION_CONFIRM = 1 << 0, ARC_ACTION_BACK = 1 << 1, ARC_ACTION_MOVE = 1 << 2 };

typedef struct ArcInputInfo {
  uint16_t size;       /* sizeof(ArcInputInfo) */
  uint8_t axes;        /* analog axes: 0, 2 or 4 */
  uint8_t pointer;     /* 1 = a touch panel or other pointer */
  uint32_t buttons;    /* ARC_BTN_* that can be pressed now */
} ArcInputInfo;

/* The pointer in canvas coordinates (the OS maps the panel through the canvas mode). */
typedef struct ArcPointer {
  int16_t x, y;
  uint8_t down, pressed, released, reserved; /* this frame */
} ArcPointer;

/* ================= display ================= */

enum { ARC_PANEL_MONO = 0, ARC_PANEL_COLOR = 1 }; /* masks: bit (1 << ARC_PANEL_*) */
/* Canvas pixel formats (ArcDisplayInfo.formats, ArcCanvasRequest.formats are masks of 1 << format). */
enum { ARC_CANVAS_INDEX4 = 0, ARC_CANVAS_INDEX8 = 1 };
/* How the canvas is placed on the panel. FIT: the largest whole-number scale, centred,
   never stretched. NATIVE: scale 1; the game lays out the whole panel itself. */
enum { ARC_CANVAS_FIT = 0, ARC_CANVAS_NATIVE = 1 };

typedef struct ArcDisplayInfo {
  uint16_t size;          /* sizeof(ArcDisplayInfo) */
  uint8_t panel;          /* ARC_PANEL_* */
  uint8_t portrait;       /* 1 when taller than wide, as mounted */
  uint16_t w, h;          /* panel pixels */
  uint16_t formats;       /* bit (1 << ARC_CANVAS_*) for each canvas format */
  uint16_t reserved;
  uint16_t safe_left, safe_top, safe_right, safe_bottom; /* panel pixels hidden or rounded off */
} ArcDisplayInfo;

typedef struct ArcCanvasRequest {
  uint16_t min_w, min_h;  /* the smallest canvas the game can lay out */
  uint16_t max_w, max_h;  /* the largest it wants; 0 = no limit */
  uint16_t formats;       /* bit (1 << ARC_CANVAS_*) it can draw in, best first by value */
  uint8_t policy;         /* ARC_CANVAS_FIT or ARC_CANVAS_NATIVE */
  uint8_t reserved;
} ArcCanvasRequest;

typedef struct ArcCanvasMode {
  uint16_t w, h;          /* canvas pixels */
  uint8_t format;         /* ARC_CANVAS_* */
  uint8_t scale;          /* panel pixels per canvas pixel */
  int16_t x, y;           /* top-left corner on the panel */
} ArcCanvasMode;

/* ================= graphics data ================= */

#define ARC_FLIP_X 1u
#define ARC_FLIP_Y 2u
#define ARC_NO_COLOR 0xFFu /* transparent index / empty tile */
#define ARC_RGB565_KEY 0xF81Fu /* see-through in a keyed RGB565 surface (magenta) */

/* Image data. Register it with gfx->image() and keep it unchanged until the
   game exits; the backend may copy it into its own memory. */
typedef struct ArcSprite {
  uint16_t w, h;       /* size of one frame */
  uint8_t bpp;         /* 4 (two pixels per byte, high nibble first) or 8 */
  uint8_t transparent; /* palette index drawn as see-through, or ARC_NO_COLOR */
  uint16_t frames;
  const uint8_t *data; /* frames * h rows; a row is w (8 bpp) or (w+1)/2 (4 bpp) bytes */
} ArcSprite;

/* A map of tiles; the tiles are the frames of an image passed to gfx->tilemap(). */
typedef struct ArcTilemap {
  uint16_t cols, rows;
  uint16_t tile_w, tile_h; /* must equal the tile image's frame size */
  const uint8_t *map;      /* cols*rows tile numbers, row by row; ARC_NO_COLOR = empty */
} ArcTilemap;

/* Resource handles are > 0. Errors: */
enum { ARC_GFX_EINVAL = -1, ARC_GFX_EFULL = -2, ARC_GFX_ENOMEM = -3, ARC_GFX_EUNSUPPORTED = -4 };
#define ARC_GFX_FONTS 8   /* fonts, the three built-in ones included */

/* Pixel formats of a game surface. */
enum {
  ARC_PIXELS_INDEX4 = 4,  /* palette indexes, two per byte, high nibble first */
  ARC_PIXELS_INDEX8 = 8,  /* palette indexes */
  ARC_PIXELS_RGB565 = 16, /* colours, mapped to the nearest palette entry; no transparency, no remap */
};

/* Whole-frame effects, by name. ArcGfxInfo.effects has bit (1 << ARC_FX_*) for each the
   board shows. strength 0 turns an effect off. */
enum {
  ARC_FX_SCANLINES = 1, /* darken every other panel line; strength = darkness 1..255 */
  ARC_FX_PIXELATE = 2,  /* show the frame in blocks; strength = block size 2..16 */
};
enum { ARC_RENDER_SOFTWARE = 1, ARC_RENDER_GPU = 2 };
typedef struct ArcGfxInfo {
  uint16_t size;      /* sizeof(ArcGfxInfo) */
  uint8_t render;     /* ARC_RENDER_*: how this board draws frames */
  uint8_t images;     /* images and surfaces that can be registered at once */
  uint16_t effects;   /* bit (1 << ARC_FX_*) for each effect this board shows */
  uint16_t reserved;
} ArcGfxInfo;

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

/* ================= audio ================= */

#define ARC_TONES_END 0x8000
#define ARC_TONES_REPEAT 0x8001
#define ARC_TONE_HIGH_VOLUME 0x8000 /* bit 15 of a frequency */

enum { ARC_WAVE_SQUARE = 0, ARC_WAVE_TRIANGLE = 1, ARC_WAVE_NOISE = 2, ARC_WAVE_SAMPLE = 3 };
#define ARC_SND_CHANNELS 4
typedef struct ArcSample {
  const int8_t *pcm;
  uint32_t length;   /* frames: a stereo sample has two values, left and right, in each */
  uint16_t rate;     /* Hz */
  uint8_t loop;
  uint8_t channels;  /* 2 = stereo (audio 1.2); 0 or 1 = mono */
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

/* ================= core ================= */

enum { ARC_EVENT_NONE = 0, ARC_EVENT_PAUSE = 1, ARC_EVENT_RESUME = 2, ARC_EVENT_EXIT = 3 };

/* Services this console can reach for this game right now (ArcCaps.services).
   Whether an interface exists is query()'s answer; what is soldered on or plugged
   in is ArcCaps.hardware (ARC_HW_*, arc_format.h). */
enum {
  ARC_SERVICE_ARCLET_NETWORK = 1 << 0, /* signed in and the service answers */
  ARC_SERVICE_CLOUD_DATABASE = 1 << 1, /* enabled for this game and this launch */
  ARC_SERVICE_CLOUD_FILES = 1 << 2,
};
typedef struct ArcCaps {
  uint16_t size;           /* sizeof(ArcCaps) */
  uint8_t arch;            /* ARC_ARCH_* */
  uint8_t audio;           /* 0 none, 1 one square voice (piezo), 4 = full mixer */
  uint32_t hardware;       /* ARC_HW_* present now (arc_format.h) */
  uint32_t services;       /* ARC_SERVICE_* */
  uint32_t ram_free;       /* largest free block of internal RAM */
  uint32_t psram_free;
} ArcCaps;

/* ================= saves ================= */

enum { ARC_SAVE_ENOGAME = -1, ARC_SAVE_EBADNAME = -2 };
enum { ARC_SAVE_EIO = -4, ARC_SAVE_ENOTFOUND = -5, ARC_SAVE_EBUSY = -6, ARC_SAVE_EINVAL = -7 };
#define ARC_SAVE_NAME_MAX 32
typedef struct {
  char name[ARC_SAVE_NAME_MAX + 1];
  uint32_t size;
} ArcSaveEntry;

/* ================= net ================= */

/* Only for games that list the net interface, only to the hosts listed in game.json
   "net": {"hosts": [...]}, and only after the player allowed it on the first start. */
enum { ARC_NET_OFF = 0, ARC_NET_CONNECTING = 1, ARC_NET_ONLINE = 2, ARC_NET_DENIED = 3 };
enum {
  ARC_NET_EDENIED = -1,  /* no permission */
  ARC_NET_EOFFLINE = -2, /* no Wi-Fi */
  ARC_NET_EHOST = -3,    /* not https://, or a host the game did not list */
  ARC_NET_ETOOBIG = -4,  /* the answer does not fit the buffer */
  ARC_NET_EFAIL = -5,    /* the request failed (see *status) */
};
#define ARC_CONTENT_QUOTA (256u * 1024u) /* bytes of downloaded content per game */
enum { ARC_CONTENT_EBADNAME = -1, ARC_CONTENT_EQUOTA = -2, ARC_CONTENT_EIO = -3 };

/* ================= the interface tables, version 1.0 ================= */

typedef struct ArcCoreApi {
  ArcInterface hdr;
  uint32_t (*millis)(void);
  uint32_t (*micros)(void);
  void (*delay_ms)(uint32_t ms);
  uint32_t (*random32)(void);            /* hardware RNG */
  void (*log)(const char *msg);          /* debug log to the serial console */
  const char *(*system_version)(void);
  int (*battery_percent)(void);          /* -1 = unknown */
  int (*language)(void);                 /* ARC_LANG_* chosen in system settings */
  int (*should_exit)(void);              /* true once the player asked to leave (HOME) */
  void (*exit_to_launcher)(void);        /* should_exit() turns true; return from game_main */
  int (*poll_event)(void);               /* ARC_EVENT_*; EXIT = save now, then return */
  void (*set_frame_rate)(uint32_t fps);  /* default 30 */
  /* Waits and updates input. Returns actual ms since the previous frame,
     or one nominal period on the first frame. */
  uint32_t (*next_frame)(void);
  uint32_t (*frame_count)(void);
  const ArcCaps *(*caps)(void);
} ArcCoreApi;

typedef struct ArcDisplayApi {
  ArcInterface hdr;
  void (*info)(ArcDisplayInfo *out);
  /* The mode the OS would open for this request: 0, or ARC_GFX_EUNSUPPORTED when no
     canvas of at least min_w x min_h in one of the formats fits the panel, or
     ARC_GFX_ENOMEM when none fits the game's memory. */
  int32_t (*choose)(const ArcCanvasRequest *request, ArcCanvasMode *out);
  /* Opens (or re-opens) the canvas in a mode from choose(): 0 or ARC_GFX_E*. */
  int32_t (*open)(const ArcCanvasMode *mode);
  void (*mode)(ArcCanvasMode *out);      /* the open canvas; all zero before open */
} ArcDisplayApi;

typedef struct ArcGfxApi {
  ArcInterface hdr;
  void (*info)(ArcGfxInfo *out);
  int (*width)(void);                    /* the open canvas, 0 before display->open */
  int (*height)(void);
  void (*palette)(uint32_t first, uint32_t count, const uint16_t *rgb565);
  void (*mono_map)(const uint8_t *levels); /* per colour 0..16 brightness on mono; NULL = by luminance */
  void (*remap)(uint32_t from, uint32_t to); /* draw `from` as `to` from now on (from==to resets) */
  void (*camera)(int x, int y);          /* offset for images and tilemaps (world coordinates) */
  void (*clip)(int x, int y, int w, int h); /* w <= 0 = whole canvas */
  void (*clear)(uint32_t color);
  void (*pixel)(int x, int y, uint32_t color);
  void (*line)(int x0, int y0, int x1, int y1, uint32_t color);
  void (*rect)(int x, int y, int w, int h, uint32_t color);
  void (*fill_rect)(int x, int y, int w, int h, uint32_t color);
  void (*circle)(int x, int y, int r, uint32_t color);
  void (*fill_circle)(int x, int y, int r, uint32_t color);
  /* Resources. image() registers image data and returns its handle; the same
     data returns the same handle, so calling it again is cheap but not free. */
  int32_t (*image)(const ArcSprite *s);
  /* A surface: w x h pixels of ARC_PIXELS_* in the game's memory budget, for
     pixels the game computes or reads. *pixels gets the memory (rows of w
     pixels, w*bpp/8 bytes rounded up). Call touch() after changing it;
     draws use the contents as they are at touch(). Returns an image handle.
     An RGB565 surface with transparent != ARC_NO_COLOR does not draw pixels
     of the colour ARC_RGB565_KEY. */
  int32_t (*surface)(uint32_t w, uint32_t h, uint32_t format, uint32_t transparent, uint8_t **pixels);
  void (*touch)(int32_t image);
  void (*release)(int32_t image);        /* forget an image; frees a surface's memory */
  void (*draw)(int32_t image, uint32_t frame, int x, int y, uint32_t flags); /* world coords */
  void (*tilemap)(int32_t tiles, const ArcTilemap *m, int x, int y); /* map origin in world coords */
  /* Effects by name, for the whole frame from now on: 0, or ARC_GFX_EUNSUPPORTED. */
  int32_t (*effect)(uint32_t effect, uint32_t strength);
  /* What is under a point. Images, filled rectangles and filled circles drawn
     after tag(t) carry t (0 = none) until the next tag. pick returns the tag of
     the topmost one covering canvas point x, y in the last shown frame
     (a transparent image pixel does not cover), or 0. */
  void (*tag)(uint32_t tag);
  uint32_t (*pick)(int x, int y);
  void (*end_frame)(void);               /* show the frame; waits if the display is still busy */
} ArcGfxApi;

typedef struct ArcTextApi {
  ArcInterface hdr;
  int32_t (*font)(const ArcFont *f);     /* register a font; returns its handle */
  const ArcFont *(*font_data)(int32_t font); /* the font's metrics and glyphs; NULL = no such font */
  void (*use)(int32_t font);             /* handle from font() or ARC_FONT_* */
  int (*draw)(const char *utf8, int x, int y, uint32_t color, uint32_t align); /* returns width */
  int (*width)(const char *utf8);
  int (*box)(const char *utf8, int x, int y, int w, uint32_t color, uint32_t align); /* wraps; returns height */
  const char *(*tr)(const ArcStrings *t, uint32_t id); /* string in the system language, English fallback */
} ArcTextApi;

typedef struct ArcInputApi {
  ArcInterface hdr;
  void (*info)(ArcInputInfo *out);       /* changes when a gamepad comes or goes */
  /* The state below is updated by core->next_frame(), or by update() in a game that runs
     its own frame loop (the Arduboy layer). */
  void (*update)(void);
  uint16_t (*held)(void);
  uint16_t (*pressed)(void);
  uint16_t (*released)(void);
  uint16_t (*repeat)(void);              /* pressed this frame, or auto-repeated */
  uint16_t (*frames)(uint32_t button);   /* frames the button has been held, 0 = up */
  void (*set_repeat)(uint32_t delay_ms, uint32_t rate_ms); /* 0 = no auto-repeat */
  int16_t (*stick)(uint32_t axis);       /* 0 lx, 1 ly, 2 rx, 3 ry: -32767..32767, y negative = up */
  void (*pointer)(ArcPointer *out);      /* all zero without a pointer */
  void (*rumble)(uint32_t ms);           /* gamepad vibration, if any */
} ArcInputApi;

typedef struct ArcAudioApi {
  ArcInterface hdr;
  /* tones: one square-wave voice on mixer channel 0. hz 0 = silence, ms 0 = until stopped */
  void (*tone)(uint32_t hz, uint32_t ms);
  /* {hz, ms}, ..., ARC_TONES_END or ARC_TONES_REPEAT; read while playing */
  void (*tone_sequence)(const uint16_t *seq);
  void (*tone_stop)(void);
  int (*tone_playing)(void);
  /* the 4-channel mixer (a piezo plays channel 0 only) */
  void (*note)(uint32_t ch, uint32_t wave, uint32_t hz, uint32_t volume, uint32_t ms); /* volume 0..15, ms 0 = hold */
  void (*sample)(uint32_t ch, const ArcSample *s, uint32_t volume);
  void (*stop)(uint32_t ch);
  void (*music_play)(const ArcSong *song);
  void (*music_stop)(void);
  int (*music_playing)(void);
  /* 1.1: the game's own mixer, played on top of the four channels.
     stream_open takes a buffer of `frames` samples that stays the game's memory until
     stream_close or exit; 0 on success, -1 without a PCM output (a piezo) or on bad values.
     Mono int16, 4000..48000 Hz. stream_write never waits: it copies what fits and returns
     the samples taken. An empty queue is silent. */
  int32_t (*stream_open)(int16_t *buffer, uint32_t frames, uint32_t rate);
  uint32_t (*stream_write)(const int16_t *pcm, uint32_t frames);
  uint32_t (*stream_space)(void);        /* samples stream_write would take now */
  void (*stream_close)(void);
  /* 1.2: stereo, heard where caps()->hardware has ARC_HW_STEREO. One speaker plays both
     sides together and ignores pan.
     pan: -100 left, 0 centre, 100 right, for what the game plays on the channel.
     music_mix: volume (0..15, 15 = as written in the song) and pan of music on all its
     channels. Both stay until changed or the game exits.
     stream_open_stereo: like stream_open, with left and right values in turn; the buffer
     holds frames * 2 values, and stream_write and stream_space count frames. */
  void (*pan)(uint32_t ch, int32_t pan);
  void (*music_mix)(uint32_t volume, int32_t pan);
  int32_t (*stream_open_stereo)(int16_t *buffer, uint32_t frames, uint32_t rate);
} ArcAudioApi;
#define ARC_AUDIO_STREAM 1
#define ARC_AUDIO_STEREO 1

/* Game-task only; names are 1..32 bytes. read returns bytes (0 at EOF); list returns
   1 for an entry or 0 at end (enumerate from 0 without changing saves between calls);
   remove returns 1 if removed, 0 if absent. begin declares the exact length, append
   returns bytes written, finish(1) commits and finish(0) aborts: 0 on success. One
   unpublished write per session; a failed write or the game's exit discards it. */
typedef struct ArcSavesApi {
  ArcInterface hdr;
  int32_t (*read)(const char *name, uint32_t offset, void *buf, uint32_t size);
  int32_t (*list)(uint32_t index, ArcSaveEntry *entry);
  int32_t (*remove)(const char *name);
  int32_t (*begin)(const char *name, uint32_t size);
  int32_t (*append)(const void *buf, uint32_t size);
  int32_t (*finish)(int commit);
} ArcSavesApi;

/* Game-task only. prefer_external asks for PSRAM with internal RAM fallback.
   Blocks are freed when the game exits. */
typedef struct ArcMemoryApi {
  ArcInterface hdr;
  void *(*alloc)(size_t bytes, int prefer_external);
  void *(*resize)(void *ptr, size_t bytes, int prefer_external);
  void (*free)(void *ptr);
  void (*stats)(ArcMemoryStats *stats);
} ArcMemoryApi;

/* Game-task only. read returns bytes copied (0 at end) or -1; map returns NULL when
   the block cannot be mapped. The read-only view lasts until the game exits. */
typedef struct ArcResourcesApi {
  ArcInterface hdr;
  uint32_t (*size)(void);
  int32_t (*read)(uint32_t offset, void *buf, uint32_t size);
  const uint8_t *(*map)(void);
} ArcResourcesApi;

typedef struct ArcNetApi {
  ArcInterface hdr;
  int (*status)(void);                   /* ARC_NET_* */
  uint32_t (*time_unix)(void);           /* UTC seconds from the network; 0 = not known yet */
  /* HTTPS GET into buf. Blocks (up to ~20 s). Returns the body's length, or ARC_NET_E*.
     *status (may be NULL) gets the HTTP status. */
  int32_t (*http_get)(const char *url, void *buf, uint32_t size, int32_t *status);
  /* Content the game downloaded: files of its own on the games volume, ARC_CONTENT_QUOTA
     bytes in all, deleted with the game. Names: 1..24 of [a-z0-9_.-].
     Results: bytes, 0 = no such file, or ARC_CONTENT_E*. */
  int32_t (*content_save)(const char *name, const void *data, uint32_t size);
  int32_t (*content_load)(const char *name, uint32_t offset, void *buf, uint32_t size);
  int32_t (*content_size)(const char *name);
  int32_t (*content_erase)(const char *name);
} ArcNetApi;

/* Nearby multiplayer (local.h). Each call fills *state with the current room. */
typedef struct ArcLocalApi {
  ArcInterface hdr;
  int32_t (*host)(uint32_t channel, ArcLocal *state);
  int32_t (*scan)(uint32_t channel, ArcLocal *state);
  int32_t (*join)(uint32_t room, ArcLocal *state);
  int32_t (*ready)(uint32_t ready, ArcLocal *state);
  int32_t (*start)(ArcLocal *state);
  int32_t (*poll)(ArcLocal *state);      /* a received message is in state->data */
  int32_t (*send)(ArcLocal *state);      /* sends state->data[0..size) */
  int32_t (*leave)(ArcLocal *state);
} ArcLocalApi;

/* Arclet Network. A request is an ArcSessionRequest (local.h) with its action, followed
   by the action's extra bytes (a queue ticket, an instance template); the answer of the
   last request is read with result(). match_* carry game messages of the running match. */
typedef struct ArcOnlineApi {
  ArcInterface hdr;
  int32_t (*begin)(const void *request, uint32_t size); /* 0 = accepted */
  /* 0 pending; > 0 bytes of the answer copied to out; < 0 an error */
  int32_t (*result)(void *out, uint32_t capacity);
  int32_t (*match_poll)(ArcLocal *state);
  int32_t (*match_send)(ArcLocal *state);
} ArcOnlineApi;

/* Cloud Database and Cloud Files share the shape (database_abi.h, files_abi.h):
   begin a request, write its body in order, poll until a status, read the answer. */
typedef struct ArcCloudApi {
  ArcInterface hdr;
  int32_t (*begin)(const ArcDatabaseRequest *request);
  int32_t (*write)(uint32_t offset, const void *data, uint32_t size);
  /* 0 pending; the HTTP status or a negative local error; for 200/204 *result is filled */
  int32_t (*poll)(ArcDatabaseResult *result);
  int32_t (*read)(uint32_t offset, void *buf, uint32_t capacity); /* bytes copied */
  int32_t (*cancel)(void);
} ArcCloudApi;
typedef ArcCloudApi ArcDatabaseApi;
typedef ArcCloudApi ArcFilesApi;

typedef struct ArcAchievementsApi {
  ArcInterface hdr;
  /* 1 = unlocked now, 0 = recorded, < 0 = not available */
  int32_t (*progress)(const char *code, const char *title, uint32_t goal, uint32_t progress);
} ArcAchievementsApi;

typedef struct ArcR3dInfo {
  uint16_t size;        /* sizeof(ArcR3dInfo) */
  uint8_t version;      /* ARC_R3D_VERSION of the loaded driver */
  uint8_t reserved;
  uint16_t view_w, view_h; /* the view the driver draws */
  uint16_t effects;     /* bit (1 << ARC_FX3_*) for each 3D effect the driver draws */
  uint16_t reserved2;
} ArcR3dInfo;

typedef struct ArcR3dApi {
  ArcInterface hdr;
  void (*info)(ArcR3dInfo *out);
  int32_t (*texture)(const ArcTexture3 *t); /* register; returns a handle, or ARC_GFX_E* */
  int32_t (*mesh)(const ArcMesh3 *m);
  void (*touch)(int32_t handle);         /* its data changed */
  void (*release)(int32_t handle);
  int32_t (*begin)(const ArcView3 *view);
  int32_t (*draw)(int32_t mesh, const ArcDraw3 *d);
  int32_t (*face)(const ArcVertex3 *v, const ArcMaterial3 *m); /* one triangle, v[3], camera space */
  int32_t (*shadow)(const ArcShadow3 *s);
  int32_t (*effect)(uint32_t effect, uint32_t strength); /* ARC_FX3_* at end */
  int32_t (*end)(int x, int y);          /* draw the view into the canvas at x, y */
  /* The tag of the nearest draw covering canvas point x, y in the last ended frame, or 0. */
  uint32_t (*pick)(int x, int y);
} ArcR3dApi;

/* ================= ArcSys: SDK convenience, not ABI =================
   The tables the module got, gathered once at start-up. An interface the OS did not
   give is NULL here; the package's required interfaces are never NULL. */
typedef struct ArcSys {
  const ArcHost *host;
  const ArcCoreApi *core;
  const ArcDisplayApi *display;
  const ArcGfxApi *gfx;
  const ArcTextApi *text;
  const ArcInputApi *input;
  const ArcAudioApi *audio;
  const ArcSavesApi *saves;
  const ArcMemoryApi *memory;
  const ArcResourcesApi *resources;
  const ArcNetApi *net;
  const ArcLocalApi *local;
  const ArcOnlineApi *online;
  const ArcDatabaseApi *database;
  const ArcFilesApi *files;
  const ArcAchievementsApi *achievements;
  const ArcR3dApi *r3d;
} ArcSys;

static inline const ArcInterface *arc_query(const ArcHost *host, uint32_t id, uint32_t version) {
  return host && host->query ? host->query(id, version) : (const ArcInterface *)0;
}

/* Fills *sys with every interface the host has. A table shorter than its layout here
   is treated as missing, so a broken host can never be called past its end. */
#define ARC_BIND_(field, type, which)                                                  \
  do {                                                                                  \
    const ArcInterface *t_ = arc_query(host, which, ARC_VERSION(1, 0));                 \
    sys->field = t_ && t_->id == (which) && t_->size >= sizeof(type) ? (const type *)t_ : (const type *)0; \
  } while (0)
static inline void arc_sys_bind(const ArcHost *host, ArcSys *sys) {
  sys->host = host;
  ARC_BIND_(core, ArcCoreApi, ARC_IF_CORE);
  ARC_BIND_(display, ArcDisplayApi, ARC_IF_DISPLAY);
  ARC_BIND_(gfx, ArcGfxApi, ARC_IF_GFX);
  ARC_BIND_(text, ArcTextApi, ARC_IF_TEXT);
  ARC_BIND_(input, ArcInputApi, ARC_IF_INPUT);
  ARC_BIND_(audio, ArcAudioApi, ARC_IF_AUDIO);
  ARC_BIND_(saves, ArcSavesApi, ARC_IF_SAVES);
  ARC_BIND_(memory, ArcMemoryApi, ARC_IF_MEMORY);
  ARC_BIND_(resources, ArcResourcesApi, ARC_IF_RESOURCES);
  ARC_BIND_(net, ArcNetApi, ARC_IF_NET);
  ARC_BIND_(local, ArcLocalApi, ARC_IF_LOCAL);
  ARC_BIND_(online, ArcOnlineApi, ARC_IF_ONLINE);
  ARC_BIND_(database, ArcDatabaseApi, ARC_IF_DATABASE);
  ARC_BIND_(files, ArcFilesApi, ARC_IF_FILES);
  ARC_BIND_(achievements, ArcAchievementsApi, ARC_IF_ACHIEVEMENTS);
  ARC_BIND_(r3d, ArcR3dApi, ARC_IF_R3D);
}
#undef ARC_BIND_

/* Convenience for small saves. For large saves, append in chunks. */
static inline int32_t arc_save_write(const ArcSys *sys, const char *name, const void *buf, uint32_t size) {
  int32_t result = sys->saves->begin(name, size);
  if (result < 0) return result;
  result = sys->saves->append(buf, size);
  if (result < 0) {
    sys->saves->finish(0);
    return result;
  }
  return sys->saves->finish(1);
}

/* Wi-Fi state, with Arclet Network folded in: ONLINE only when signed in and reachable. */
enum { ARC_NETWORK_UNAVAILABLE = 4 };
static inline int arc_network_status(const ArcSys *sys) {
  if (!sys->net) return ARC_NET_OFF;
  int state = sys->net->status();
  if (state != ARC_NET_ONLINE) return state;
  return (sys->core->caps()->services & ARC_SERVICE_ARCLET_NETWORK) ? state : ARC_NETWORK_UNAVAILABLE;
}

/* Every game defines `int game_main(const ArcSys *sys)`; the SDK's start-up code binds
   the interfaces and calls it. Return value is the exit code. */
typedef int (*GameMainFn)(const ArcSys *sys);

#ifdef __cplusplus
}
#endif

#endif /* ARCLET_SYSTEM_API_H */

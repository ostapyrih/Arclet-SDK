/* Arclet native ABI 1.0: how a module and the OS find each other.
 *
 * A module exports one entry, `int __arc_entry(const ArcHost *host)` (the SDK's
 * start-up code provides it and calls game_main). Everything the OS offers is an
 * interface: a table of functions with an ID and a version, asked for with
 * host->query. The host itself never grows beyond what is below.
 *
 *   const ArcGfxApi *gfx = (const ArcGfxApi *)host->query(ARC_IF_GFX, ARC_VERSION(1, 0));
 *
 * Rules within ABI major 1 (see os/abi-1.0.md in Arclet):
 *   - an interface version is major.minor. A minor only appends functions at the
 *     end of its table and never changes an existing slot, type, value or meaning;
 *     an incompatible change is a new major of that interface;
 *   - query(id, ARC_VERSION(major, minor)) returns the table when the OS has that
 *     major at that minor or newer, else NULL. The table's `size` tells which slots
 *     exist, so a module may use a slot from a newer minor after checking it;
 *   - an interface the package lists as required is always there: the OS refuses
 *     to start the package otherwise, with the reason. An optional one may be NULL,
 *     and the module takes its fallback.
 *
 * Plain C so that modules can be written in C or C++.
 */
#ifndef ARCLET_ABI_H
#define ARCLET_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ARC_ABI_MAJOR 1
#define ARC_ABI_MINOR 0

/* An interface version: major in the high byte, minor in the low one. */
#define ARC_VERSION(major, minor) ((uint16_t)(((major) << 8) | (minor)))
#define ARC_VERSION_MAJOR(v) ((uint16_t)(v) >> 8)
#define ARC_VERSION_MINOR(v) ((uint16_t)(v) & 0xFFu)

/* Interface IDs. Numbers are never reused. */
enum {
  ARC_IF_CORE = 1,          /* time, log, frame loop, exit, events, language, caps */
  ARC_IF_DISPLAY = 2,       /* what the screen is; choose and open a canvas */
  ARC_IF_GFX = 3,           /* 2D drawing into the canvas, images, effects, pick */
  ARC_IF_TEXT = 4,          /* fonts and UTF-8 text, translated strings */
  ARC_IF_INPUT = 5,         /* buttons, sticks, pointer, rumble */
  ARC_IF_AUDIO = 6,         /* tones, the 4-channel mixer, music */
  ARC_IF_SAVES = 7,         /* named saves */
  ARC_IF_MEMORY = 8,        /* the game's heap */
  ARC_IF_RESOURCES = 9,     /* the package's own resource block */
  ARC_IF_NET = 10,          /* Wi-Fi state, time, HTTPS GET, downloaded content */
  ARC_IF_LOCAL = 11,        /* nearby multiplayer over ESP-NOW */
  ARC_IF_ONLINE = 12,       /* Arclet Network: sessions, rooms, queues, runtime instances, RPC */
  ARC_IF_DATABASE = 13,     /* Cloud Database */
  ARC_IF_FILES = 14,        /* Cloud Files */
  ARC_IF_ACHIEVEMENTS = 15,
  ARC_IF_R3D = 16,          /* 3D drawn by a render3d driver (render3d.h) */
  ARC_IF_SYSTEM = 64,       /* system apps only (Arclet's system_app.h); never in a game's list */
  ARC_IF_LAST = 64
};

/* The first bytes of every interface table. */
typedef struct ArcInterface {
  uint16_t id;      /* ARC_IF_* */
  uint16_t version; /* ARC_VERSION(major, minor) the OS implements */
  uint32_t size;    /* bytes of the whole table, this header included */
} ArcInterface;

/* True when a table of `size` bytes has the slot `member` of `type`. */
#define ARC_HAS_SLOT(table, type, member) \
  ((table) && (table)->hdr.size >= offsetof(type, member) + sizeof(((type *)0)->member))

typedef struct ArcHost {
  uint16_t abi_major; /* ARC_ABI_MAJOR the OS runs */
  uint16_t abi_minor;
  uint32_t size;      /* sizeof(ArcHost) */
  /* The table of interface `id` at `version` or a newer minor of the same major, or NULL. */
  const ArcInterface *(*query)(uint32_t id, uint32_t version);
} ArcHost;

typedef int (*ArcEntryFn)(const ArcHost *host);

#ifdef __cplusplus
}
#endif

#endif /* ARCLET_ABI_H */

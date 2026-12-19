/* .arc module container (spec 3.5, 5.1). Pre-release: the layout may change
 * until Arclet 1.0; modules are rebuilt with the system.
 *
 *   ArcHeader                      magic "ARC2", where everything else is
 *   ArcManifest                    id, version, API, requirements and options, titles, author
 *   ArcSegment[segment_count]      one per CPU architecture
 *   segment bodies                 per segment: text | data | relocs (uint32 each)
 *   preview [w*h/8]                optional 1-bit preview, rows of bytes, MSB = leftmost pixel
 *   ArcCert                        optional: a publisher key, signed by a key the console trusts
 *   ArcSignature                   always the last 72 bytes: Ed25519 over every byte before it
 *
 * A console loads only the segment of its own architecture (ARC_ARCH_*): text into
 * executable RAM, data into DRAM, bss_size bytes of zeroed DRAM after data.
 * Every reloc names one 32-bit word that holds a pointer. At pack time the word is
 * rewritten to an offset inside its target segment; the loader adds that segment's base.
 */
#ifndef ARCLET_ARC_FORMAT_H
#define ARCLET_ARC_FORMAT_H

#include <stdint.h>

#define ARC_MAGIC 0x304C4341u      /* "ACL0" little-endian */
#define ARC_FORMAT_VERSION 0       /* pre-release */
#define ARC_DATA_LINK_BASE 0x20000000u

#define ARC_RELOC_OFFSET_MASK 0x3FFFFFFFu
#define ARC_RELOC_IN_DATA (1u << 31)   /* the word lives in data (else in text) */
#define ARC_RELOC_TO_DATA (1u << 30)   /* the word points into data/bss (else into text) */

#define ARC_SEGMENT_FLASH 1            /* reserved[2]: native flash layout */
#define ARC_SEGMENT_STREAM 2           /* reserved[2]: prefer RAM code / file reads */
#define ARC_FLASH_MAGIC 0x32504958u    /* "XIP2" */
typedef struct ArcFlashLayout {
  uint32_t magic;
  uint32_t writable_offset;           /* within initialized data */
  uint32_t resource_size;             /* immediately after this header */
  uint32_t ram_offset;                /* first byte copied by the RAM fallback */
} ArcFlashLayout;

/* CPU architectures of code segments (same values as hal::Arch). */
#define ARC_ARCH_XTENSA_ESP32 1    /* ESP32 (LX6) */
#define ARC_ARCH_XTENSA_ESP32S3 2  /* ESP32-S3 (LX7) */
#define ARC_ARCH_RISCV32 3         /* ESP32-C3/C6/P4: planned */

#define ARC_API_NATIVE 1   /* uses SystemApi directly (Arclet SDK) */
#define ARC_API_ARDUBOY 2  /* Arduboy2 compatibility layer */

#define ARC_MODE_MONO (1u << 0)   /* runs on 128x64 mono displays */
#define ARC_MODE_COLOR (1u << 1)  /* runs on colour displays */

/* Features a game needs (needs) or can use (uses). Buttons are ARC_BTN_* bits. */
#define ARC_FEAT_AUDIO (1u << 0)    /* sound is essential (rhythm games) */
#define ARC_FEAT_NET (1u << 1)      /* Wi-Fi */
#define ARC_FEAT_SD (1u << 2)       /* microSD */
#define ARC_ARCH_WASM 128
#define ARC_FEAT_MATCH (1u << 5)
#define ARC_FEAT_SERVER (1u << 6)
#define ARC_FEAT_WORLD (1u << 7)
#define ARC_FEAT_SESSIONS (1u << 8)
#define ARC_FEAT_CLOUD_DATABASE (1u << 9) /* game developer Database permission */
#define ARC_FEAT_LOCAL (1u << 4)     /* nearby multiplayer */
#define ARC_FEAT_RUMBLE (1u << 3)
#define ARC_FEAT_3D (1u << 11)     /* 3D through a render3d driver (render3d.h) */

/* What a module is (ArcManifest.kind). A system app (the Store) gets the privileged
   ArcSystemApi (system_app.h) when its signer is trusted for it. */
#define ARC_KIND_GAME 0
#define ARC_KIND_SYSTEM 1
/* A driver (render3d.h): loaded next to the games that use what it provides. Signed
   like a system app; its ArcDriverManifest says what it provides and needs. */
#define ARC_KIND_DRIVER 2

/* Hardware a console has right now (ArcCaps.hardware) or a driver needs (all of it,
   ArcDriverManifest.hardware). The board file declares what is soldered on; the kernel
   adds what it finds connected, on every caps() call: a card in the slot, a gamepad.
   Bits 16-31 are for accelerators and add-on modules, named with the first board or
   module that has one. */
#define ARC_HW_COLOR_DISPLAY (1u << 0)
#define ARC_HW_MONO_DISPLAY (1u << 1)
#define ARC_HW_PSRAM (1u << 2)
#define ARC_HW_SD (1u << 3)       /* an SD card is in the slot and mounted */
#define ARC_HW_SPEAKER (1u << 4)  /* I2S or DAC audio, the full mixer */
#define ARC_HW_PIEZO (1u << 5)    /* one square voice */
#define ARC_HW_WIFI (1u << 6)
#define ARC_HW_GAMEPAD (1u << 7)  /* an external gamepad is connected */
#define ARC_HW_KNOWN 0xFFu        /* the bits this ABI names */

/* What a driver provides (ArcDriverManifest.provides). */
#define ARC_DRIVER_RENDER3D 1 /* render3d.h; version = ARC_R3D_VERSION */

/* Follows ArcSystemManifest in a driver's manifest (header.manifest_size covers all).
   The kernel, the Store and the catalog publisher pick a driver by one rule: it provides
   the interface at the version the engine speaks, its code fits the chip, the ABI and the
   OS (like any package), and the console has all of its hardware. Among those the highest
   priority wins, then the newest version. A portable driver (software 3D) has priority 0,
   so a driver for an accelerator replaces it wherever that accelerator is present. */
#define ARC_DRIVER_MANIFEST_MAGIC 0x56524441u /* "ADRV" */
typedef struct ArcDriverManifest {
  uint32_t magic;
  uint16_t size;      /* sizeof(ArcDriverManifest), or more from a newer packer */
  uint8_t provides;   /* ARC_DRIVER_* */
  uint8_t version;    /* the interface version it implements */
  uint32_t hardware;  /* ARC_HW_* it needs, all of it */
  uint16_t priority;  /* the highest that fits wins; 0 = the portable fallback */
  uint16_t reserved;
} ArcDriverManifest;

typedef struct ArcHeader {
  uint32_t magic;           /* ARC_MAGIC */
  uint16_t format_version;  /* ARC_FORMAT_VERSION */
  uint16_t header_size;     /* sizeof(ArcHeader) */
  uint32_t manifest_offset;
  uint32_t manifest_size;
  uint32_t segment_offset;  /* ArcSegment table */
  uint32_t segment_count;
  uint32_t flags;           /* 0 or 0x5301MMFR: session policy v1, capacity, flags */
} ArcHeader;

#define ARC_MANIFEST_MAGIC 0x4D435241u /* "ARCM" */

typedef struct ArcManifest {
  uint32_t magic;            /* ARC_MANIFEST_MAGIC */
  uint16_t version;          /* ARC_FORMAT_VERSION */
  uint16_t size;             /* sizeof(ArcManifest) */
  uint32_t game_version;     /* major << 16 | minor << 8 | patch */
  uint8_t api_type;          /* ARC_API_* */
  uint8_t display_modes;     /* ARC_MODE_* */
  uint8_t axes_required;     /* analog sticks x2 axes: 0, 2 or 4 */
  uint8_t axes_used;
  uint32_t buttons_required; /* ARC_BTN_* the game cannot be played without */
  uint32_t buttons_used;     /* ARC_BTN_* it uses when present (superset of required) */
  uint32_t needs;            /* ARC_FEAT_* */
  uint32_t uses;             /* ARC_FEAT_* */
  uint32_t ram_min;          /* DRAM needed at run time beyond data+bss (canvas etc.) */
  uint32_t ram_wanted;       /* more makes it better (bigger caches) */
  uint16_t preview_w, preview_h;
  uint32_t preview_offset;   /* 0 = no preview */
  char id[28];               /* NUL-terminated */
  char title_en[32];         /* UTF-8, NUL-terminated */
  char title_uk[48];
  char author[32];
  char net_hosts[64];        /* ARC_FEAT_NET: hosts it may reach, comma-separated ("a.org,b.net") */
  uint32_t kind;             /* ARC_KIND_* */
} ArcManifest;

typedef struct ArcSegment {
  uint8_t arch;              /* ARC_ARCH_* */
  uint8_t reserved[3];
  uint16_t abi_major, abi_minor;
  uint32_t offset;           /* of text, from the start of the file */
  uint32_t text_size;        /* multiple of 4 */
  uint32_t data_size;
  uint32_t bss_size;
  uint32_t entry;            /* offset of game_main's entry in text */
  uint32_t reloc_count;
} ArcSegment;

#define ARC_CERT_MAGIC 0x43435241u /* "ARCC" */
#define ARC_SIG_MAGIC 0x47535241u  /* "ARSG" */

/* A publisher key, vouched for by a root key (the project key, or the dev key in
   developer builds). The root signs the first 64 bytes (magic .. name). */
typedef struct ArcCert {
  uint32_t magic;       /* ARC_CERT_MAGIC */
  uint32_t root_key_id; /* first 4 bytes of the root public key */
  uint8_t pub[32];      /* publisher public key */
  char name[24];        /* publisher name, NUL-terminated */
  uint8_t sig[64];      /* Ed25519 by the root over the 64 bytes above */
} ArcCert;

typedef struct ArcSignature {
  uint32_t magic;   /* ARC_SIG_MAGIC */
  uint32_t key_id;  /* first 4 bytes of the signing public key, little-endian */
  uint8_t sig[64];  /* Ed25519 over every byte before this struct */
} ArcSignature;

#endif /* ARCLET_ARC_FORMAT_H */

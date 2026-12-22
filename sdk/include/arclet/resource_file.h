/* The package's resources as a file: open, read, seek, tell. Works in C and C++.
 *
 *   ArcResourceFile f;
 *   if (arc_resource_open(&f, 0, 0) == 0) {          // the whole resource file
 *     arc_resource_seek(&f, 128, ARC_RESOURCE_SET);
 *     int32_t n = arc_resource_read(&f, buf, sizeof buf);
 *   }
 *
 * offset and size select one part of a packed file, so a game with its own archive opens
 * each entry separately. Game task only; there is nothing to close.
 */
#ifndef ARCLET_RESOURCE_FILE_H
#define ARCLET_RESOURCE_FILE_H
#include <arclet/arclet.h>

enum { ARC_RESOURCE_SET = 0, ARC_RESOURCE_CUR = 1, ARC_RESOURCE_END = 2 };

typedef struct ArcResourceFile {
  uint32_t start, size, position;
} ArcResourceFile;

/* size 0 = up to the end of the resources. 0 on success, -1 when the part is outside them. */
static inline int32_t arc_resource_open(ArcResourceFile *f, uint32_t offset, uint32_t size) {
  const uint32_t total = arc_sys->resources ? arc_sys->resources->size() : 0;
  f->start = f->size = f->position = 0;
  if (offset >= total || size > total - offset) return -1;
  f->start = offset;
  f->size = size ? size : total - offset;
  return 0;
}

/* Bytes read, 0 at the end, -1 on failure. */
static inline int32_t arc_resource_read(ArcResourceFile *f, void *buf, uint32_t size) {
  const uint32_t left = f->size - f->position;
  int32_t n;
  if (size > left) size = left;
  if (!size) return 0;
  n = arc_sys->resources->read(f->start + f->position, buf, size);
  if (n > 0) f->position += (uint32_t)n;
  return n;
}

/* The new position, or -1 (and no move) when it would be outside the file. */
static inline int32_t arc_resource_seek(ArcResourceFile *f, int32_t offset, int from) {
  const int64_t base = from == ARC_RESOURCE_SET ? 0 : from == ARC_RESOURCE_CUR ? f->position : f->size;
  const int64_t to = base + offset;
  if (from < ARC_RESOURCE_SET || from > ARC_RESOURCE_END || to < 0 || to > (int64_t)f->size) return -1;
  f->position = (uint32_t)to;
  return (int32_t)to;
}

static inline uint32_t arc_resource_tell(const ArcResourceFile *f) { return f->position; }

#endif /* ARCLET_RESOURCE_FILE_H */

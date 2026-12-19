#pragma once
#include <stdint.h>

/* Cloud Database through ArcDatabaseApi (system_api.h). The OS owns the game, endpoint,
   account and credentials; a request names only the collection and key. */
enum { ARC_DATABASE_GET = 1, ARC_DATABASE_PUT, ARC_DATABASE_DELETE };
enum { ARC_DATABASE_MAX_JSON = 4096, ARC_DATABASE_COLLECTION_MAX = 48, ARC_DATABASE_KEY_MAX = 48 };
enum { ARC_DATABASE_UNAVAILABLE = -100, ARC_DATABASE_BUSY, ARC_DATABASE_INVALID,
       ARC_DATABASE_NO_MEMORY, ARC_DATABASE_OFFLINE, ARC_DATABASE_CANCELLED, ARC_DATABASE_PROTOCOL };
typedef struct ArcDatabaseRequest {
  uint64_t revision;
  uint32_t schema;
  uint16_t length;
  uint8_t method, reserved;
  char collection[ARC_DATABASE_COLLECTION_MAX + 1], key[ARC_DATABASE_KEY_MAX + 1];
} ArcDatabaseRequest;

typedef struct ArcDatabaseResult {
  uint64_t revision;
  uint32_t schema;
  uint16_t length, reserved;
} ArcDatabaseResult;

/* begin(request): 0 if accepted. write(offset, data, size): the body in order,
   1..ARC_LOCAL_MAX bytes at a time. poll: 0 pending, else a terminal HTTP status or a
   negative error; for 200/204 the result header is filled. read(offset, buf, cap): the
   answer in order; the answer is consumed after its last byte. cancel: 0 acknowledges
   the local cancel (a committed write may stand). */

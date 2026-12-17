#pragma once
#include <arclet/local.h>
#include <stdint.h>

// Operations passed to SystemApi::local, not ArcSessionRequest.action values.
// Do not change the existing SystemApi table, ArcLocal, or version-1 sessions.
enum { ARC_CLOUD_DATABASE_BEGIN = 12, ARC_CLOUD_DATABASE_WRITE,
       ARC_CLOUD_DATABASE_POLL, ARC_CLOUD_DATABASE_READ, ARC_CLOUD_DATABASE_CANCEL };
enum { ARC_DATABASE_GET = 1, ARC_DATABASE_PUT, ARC_DATABASE_DELETE };
enum { ARC_DATABASE_MAX_JSON = 4096, ARC_DATABASE_COLLECTION_MAX = 48, ARC_DATABASE_KEY_MAX = 48 };
enum { ARC_DATABASE_UNAVAILABLE = -100, ARC_DATABASE_BUSY, ARC_DATABASE_INVALID,
       ARC_DATABASE_NO_MEMORY, ARC_DATABASE_OFFLINE, ARC_DATABASE_CANCELLED, ARC_DATABASE_PROTOCOL };
// Header of a v1 request in ArcLocal.data. Chunks are sent without any game,
// endpoint, account, credential, namespace or channel fields. The OS owns them.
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

// BEGIN: request header and msg.size = sizeof(header); returns 0 if accepted.
// WRITE: arg = exact next offset, msg.size = bytes, 1..ARC_LOCAL_MAX.
// POLL: 0 pending; terminal HTTP status or negative local error; for 200/204 msg
// contains result header. READ: arg = exact next offset, msg.size = requested
// capacity; actual count is returned, response is consumed after the final byte.
// CANCEL: 0 acknowledges local cancellation (may not undo a committed write).

#pragma once
#include <arclet/local.h>

// Queue requests: ArcSessionRequest, then a NUL-terminated ticket (65 bytes).
enum { ARC_QUEUE_JOIN = 24, ARC_QUEUE_POLL, ARC_QUEUE_CANCEL };
enum { ARC_QUEUE_WAITING = 1, ARC_QUEUE_ASSIGNED, ARC_QUEUE_CANCELLED,
       ARC_QUEUE_DISABLED, ARC_QUEUE_EXPIRED, ARC_QUEUE_ENDED };
typedef struct ArcQueueResult {
  uint8_t state;
  char code[13]; /* Session code after assignment */
  char ticket[65]; /* Queue ticket, not the UDP credential */
} ArcQueueResult;

#pragma once
#include <arclet/queue_wire.h>
#include <arclet/arclet.h>
#include <string.h>

namespace arc {
// Shares the one asynchronous control channel with Sessions and Services.
class Matchmaking {
  bool pending = false;
  bool begin(uint8_t action) {
    ARCLET_MARK_USE(sessions);
    ARCLET_MARK_USE(matchmaking);
    if (pending || !(sys().caps()->flags & ARC_CAP_SESSIONS)) return false;
    ArcLocal frame{};
    ArcSessionRequest r{};
    r.action = action;
    memcpy(frame.data, &r, sizeof r);
    if (action != ARC_QUEUE_JOIN) {
      if (!result.ticket[0] || result.ticket[64]) return false;
      memcpy(frame.data + sizeof r, result.ticket, sizeof result.ticket);
    }
    pending = sys().local(ARC_SESSION_BEGIN, 0, &frame) == 0;
    return pending;
  }
public:
  ArcQueueResult result{};
  bool busy() const { return pending; }
  bool join() { return begin(ARC_QUEUE_JOIN); }
  bool refresh() { return begin(ARC_QUEUE_POLL); }
  bool cancel() { return begin(ARC_QUEUE_CANCEL); }
  // 0 pending; 200 means result is available. Drop back to Sessions::resume
  // with result.code for any later disconnect after the match is assigned.
  int poll() {
    if (!pending) return -1;
    ArcLocal frame{};
    const int status = sys().local(ARC_SESSION_RESULT, 0, &frame);
    if (status != 0) {
      pending = false;
      if (status == 200) memcpy(&result, frame.data, sizeof result);
    }
    return status;
  }
};
}

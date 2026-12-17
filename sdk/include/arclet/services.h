#pragma once
#include <arclet/sessions.h>
namespace arc {
// Shares the single pending request with Sessions. Keep one instance per game.
class Services : public Sessions {
 public:
  bool rpc(const char *function,const char *nonce,const void *data,unsigned size) {
    ARCLET_MARK_USE(services);
    if (busy() || !(sys().caps()->flags & ARC_CAP_SESSIONS) || size>64 || (size&&!data)) return false;
    ArcSessionRequest r{};
    r.action=ARC_GAME_RPC; r.limit=size;
    if (!copy(r.code,nonce)||!copy(r.tag,function)) return false;
    ArcLocal msg{};
    memcpy(msg.data,&r,sizeof r);
    if (size) memcpy(msg.data+sizeof r,data,size);
    pending=sys().local(ARC_SESSION_BEGIN,0,&msg)==0;
    return pending;
  }
  const unsigned char *value() const { return (const unsigned char *)result.entries; }
};
}

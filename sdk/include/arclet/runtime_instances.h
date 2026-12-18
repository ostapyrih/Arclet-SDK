#pragma once
#include <arclet/arclet.h>
#include <arclet/instance_wire.h>
#include <string.h>

namespace arc {
// This client shares the asynchronous local Session channel. Do not start a
// Sessions, Matchmaking or Services request until RuntimeInstances::poll ends.
class RuntimeInstances {
  uint8_t pending = 0;
  char active[13]{};

  template<size_t N> static bool copy(char (&dst)[N], const char *src) {
    if (!src || !*src || strlen(src)>=N) return false;
    strcpy(dst,src);
    return true;
  }
  bool begin(uint8_t kind,const char *serverTemplate,const char *key) {
    ARCLET_MARK_USE(sessions);
    ARCLET_MARK_USE(runtime_instances);
    if (pending || !(sys().caps()->flags & ARC_CAP_SESSIONS)) return false;
    ArcLocal frame{};
    ArcSessionRequest req{};
    if (!copy(req.tag,serverTemplate)) return false;
    req.action=kind;
    if (kind==ARC_INSTANCE_TRANSFER && !copy(req.code,active)) return false;
    char instanceKey[65]{};
    if (!copy(instanceKey,key)) return false;
    memcpy(frame.data,&req,sizeof req);
    memcpy(frame.data+sizeof req,instanceKey,sizeof instanceKey);
    if (sys().local(ARC_SESSION_BEGIN,0,&frame)!=0) return false;
    pending=kind;
    return true;
  }
public:
  ArcInstanceResult result{};
  bool busy() const { return pending!=0; }
  const char *activeCode() const { return active; }
  bool prepare(const char *serverTemplate,const char *key) {return begin(ARC_INSTANCE_PREPARE,serverTemplate,key);}
  bool join(const char *serverTemplate,const char *key) {return begin(ARC_INSTANCE_JOIN,serverTemplate,key);}
  bool transfer(const char *serverTemplate,const char *key) {return begin(ARC_INSTANCE_TRANSFER,serverTemplate,key);}
  // -1: transport failure; 0: wait; 200: ready/admitted; other: HTTP rejection.
  // Transfer does not change activeCode() until the new server acknowledges UDP.
  int poll() {
    if (!pending) return -1;
    ArcLocal frame{};
    int status=sys().local(ARC_SESSION_RESULT,0,&frame);
    if (!status) return 0;
    if (status==200) {
      memcpy(&result,frame.data,sizeof result);
      if (pending!=ARC_INSTANCE_PREPARE) memcpy(active,result.code,sizeof active);
    }
    pending=0;
    return status;
  }
};
}

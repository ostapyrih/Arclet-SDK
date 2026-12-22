#include <arclet/world_server.h>
struct Counter { unsigned int value; };
static Counter counter{};
static arc::Players users;
int arc_event(int kind,int seat,int size) {
  users.event(kind,seat,size);
  unsigned char press;
  if (kind==ARC_PACKET && users.command(seat,size,press) && press==1) counter.value++;
  return kind==ARC_TICK ? users.snapshot(counter) : 0;
}

ARC_SESSION_INIT(unsigned capacity) { return capacity<=8; }
ARC_SESSION_ACCEPT(unsigned long long account,unsigned seat) { return account!=0 && seat<8; }

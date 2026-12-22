#pragma once
// Server ABI v1. No imports. Return the number of bytes to broadcast from
// packet, or zero. The host supplies the authenticated seat (0..3).
enum { ARC_JOIN = 1, ARC_PACKET, ARC_TICK, ARC_LEAVE, ARC_FINISH };
static unsigned char packet[230];
extern "C" __attribute__((export_name("arc_buffer"))) unsigned char *arc_buffer() { return packet; }
extern "C" __attribute__((export_name("arc_event"))) int arc_event(int event, int seat, int size);

// Optional for Universal Sessions. Return 1 to accept. Restore runs before init.
#define ARC_SESSION_INIT extern "C" __attribute__((export_name("arc_init"))) int arc_init
#define ARC_SESSION_ACCEPT extern "C" __attribute__((export_name("arc_accept"))) int arc_accept
constexpr int ARC_END_SESSION = -2; // from arc_event, checkpoints keyed state

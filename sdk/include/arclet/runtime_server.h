#pragma once
#include <arclet/world_server.h>

// Optional managed Runtime hooks. Return 1 to accept. 'packet' contains
// exactly length bytes; it is not NUL-terminated unless the game copies it.
#define ARC_INSTANCE_KEY(length) extern "C" int arc_instance(int length)
#define ARC_INSTANCE_TRANSFER_ALLOWED(account,length) extern "C" int arc_transfer(unsigned long long account,int length)
// arc_instance: the opaque UTF-8 key, called before arc_init.
// arc_transfer: destination template + NUL + destination key, on the source
// server. Use it as an authorization check, not as a save/mutation callback.

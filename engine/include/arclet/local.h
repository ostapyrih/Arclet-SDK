#pragma once
#include <stdint.h>

/* Nearby multiplayer (ArcLocalApi) and the messages of a running match (ArcOnlineApi). */
enum { ARC_LOCAL_MAX = 230, ARC_LOCAL_PLAYERS = 4 };
enum { ARC_LOCAL_IDLE, ARC_LOCAL_SEARCH, ARC_LOCAL_JOINING, ARC_LOCAL_LOBBY,
       ARC_LOCAL_PLAYING, ARC_LOCAL_LOST };

typedef struct ArcLocal {
  uint32_t room, rooms[4];
  uint8_t state, slot, players, ready; /* players and ready are bit masks */
  uint8_t sender, size, data[ARC_LOCAL_MAX];
} ArcLocal;

/* ArcOnlineApi requests: ArcSessionRequest.action. Credentials stay in the OS. */
enum {
  ARC_SESSION_CREATE = 1, ARC_SESSION_FIND = 2, ARC_SESSION_JOIN = 3, ARC_SESSION_RESUME = 4,
  ARC_SESSION_START = 5, ARC_SESSION_INVITE = 6, ARC_SESSION_LEAVE = 7,
  ARC_GAME_RPC = 12,
  ARC_ROOM_CURRENT = 13, ARC_ROOM_CREATE = 14, ARC_ROOM_QUICK = 15, ARC_ROOM_JOIN = 16,
  ARC_ROOM_READY = 17, ARC_ROOM_START = 18, ARC_ROOM_TICKET = 19, ARC_ROOM_LEAVE = 20,
  /* 24..26 queue_wire.h, 27..29 instance_wire.h */
};
enum { ARC_ROOM_HOST = 1, ARC_ROOM_STARTED = 2 };
enum { ARC_SESSION_ANY = 0, ARC_SESSION_RELAY = 1, ARC_SESSION_WASM = 2 };
typedef struct ArcSessionRequest {
  uint32_t cursor;
  uint8_t action, limit, flags, mode;
  char code[13], tag[25], save[25], nick[21];
} ArcSessionRequest;
typedef struct ArcSessionEntry {
  char code[13], tag[25];
  uint8_t count, limit, mode;
} ArcSessionEntry;
typedef struct ArcSessionResult {
  uint32_t next;
  char code[13];
  uint8_t count, canCreate;
  ArcSessionEntry entries[4];
} ArcSessionResult;

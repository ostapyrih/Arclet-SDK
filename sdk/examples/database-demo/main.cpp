#include <arclet/database.h>
#include <stdio.h>
#include <string.h>

// One acceptance sequence for Studio Local and a real Development build.
// A checks the player's private collection, B checks a shared read-only record.
namespace {
constexpr char kPrivate[] = "diagnostics", kShared[] = "notice", kNews[] = "news";
// JSONB may normalize key order and whitespace; use one canonical string field.
constexpr char kFirst[] = "{\"proof\": \"Arclet SDK payload: "
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+\"}";
constexpr char kSecond[] = "{\"proof\": \"Arclet SDK update\"}";
constexpr char kStale[] = "{\"proof\": \"This write must be refused\"}";
static_assert(sizeof kFirst > ARC_LOCAL_MAX);

enum Op : uint8_t { Put, Get, Erase };
struct Step {
  Op op;
  int16_t code;      // the only accepted status
  const char *body;  // Put: sent. Get: expected bytes, or null to compare with the first read
  bool stale;        // Put with the revision before the last one
};
constexpr Step kOwner[] = {
  {Put, 204, kFirst, false}, {Get, 200, kFirst, false},
  {Put, 204, kSecond, false}, {Put, 409, kStale, true}, {Get, 200, kSecond, false},
  {Erase, 204, nullptr, false}, {Get, 404, nullptr, false},
};
constexpr Step kReader[] = {
  {Get, 200, nullptr, false}, {Put, 403, kStale, false}, {Get, 200, nullptr, false},
};

uint32_t mix(uint32_t hash, const char *data, size_t size) {  // FNV-1a
  for (size_t i = 0; i < size; ++i) hash = (hash ^ uint8_t(data[i])) * 16777619u;
  return hash;
}
}

extern "C" int game_main(const ArcSys *sys) {
  if (arc::openCanvas() != 0) return -1;
  arc::Database db;
  arc::frameRate(30);
  arc::font(ARC_FONT_SMALL);
  char status[32] = "Ready", key[24]{};
  const Step *steps = nullptr;
  const char *collection = nullptr;
  size_t count = 0, at = 0, offset = 0;
  uint32_t schema = 1, hash = 0, firstHash = 0;
  uint64_t revision = 0, previous = 0;
  bool sent = false, reading = false, matched = true;
  if (!db.available()) {
    strcpy(status, "Cloud Data unavailable");
    sys->core->log("Cloud Database Demo: no trusted Database transport; no requests");
  }
  const auto fail = [&](int32_t code) {
    snprintf(status, sizeof status, "Step %u: %ld", unsigned(at + 1), long(code));
    db.cancel();
    steps = nullptr;
  };
  const auto next = [&] {
    sent = reading = false;
    if (++at == count) {
      strcpy(status, collection == kPrivate ? "Private OK" : "Shared OK");
      steps = nullptr;
    }
  };
  while (arc::running()) {
    arc::nextFrame();
    const bool a = arc::pressed(ARC_BTN_A), b = arc::pressed(ARC_BTN_B);
    if (steps && b) {
      db.cancel();
      steps = nullptr;
      strcpy(status, "Cancelled");
    } else if (!steps && db.available() && (a || b)) {
      steps = a ? kOwner : kReader;
      count = a ? sizeof kOwner / sizeof *kOwner : sizeof kReader / sizeof *kReader;
      collection = a ? kPrivate : kShared;
      // Every private run creates its own record and removes it at the end.
      if (a) snprintf(key, sizeof key, "run-%08lx", (unsigned long)sys->core->random32());
      else strcpy(key, kNews);
      at = 0;
      schema = 1;
      revision = previous = 0;
      firstHash = 0;
      sent = reading = false;
    }
    if (steps && !sent) {
      const Step &s = steps[at];
      const int32_t code =
        s.op == Put ? db.put(collection, key, schema, s.stale ? previous : revision, s.body, strlen(s.body)) :
        s.op == Get ? db.get(collection, key) : db.erase(collection, key, schema, revision);
      if (code) fail(code);
      else {
        sent = true;
        snprintf(status, sizeof status, "Step %u of %u...", unsigned(at + 1), unsigned(count));
      }
    } else if (steps && !reading) {
      const Step &s = steps[at];
      const int32_t code = db.poll();
      if (code && code != s.code) fail(code);
      else if (code == 204 && s.op == Put) {
        previous = revision;
        revision = db.result.revision;
        next();
      } else if (code == 200) {
        // A private read must return the last accepted write. A shared one starts the check.
        matched = (collection == kShared && !at) || db.result.revision == revision;
        revision = db.result.revision;
        schema = db.result.schema;
        offset = 0;
        hash = 2166136261u;
        reading = true;
      } else if (code) next();
    } else if (steps) {
      const Step &s = steps[at];
      char chunk[96];
      const auto n = db.read(chunk, sizeof chunk);
      if (n < 0) fail(n);
      else {
        const size_t size = size_t(n);
        if (s.body && (offset + size > strlen(s.body) || memcmp(chunk, s.body + offset, size))) matched = false;
        hash = mix(hash, chunk, size);
        offset += size;
        if (!db.busy()) {
          if (s.body) matched = matched && offset == strlen(s.body);
          else if (!at) firstHash = hash;
          else matched = matched && hash == firstHash;
          if (matched) next();
          else {
            snprintf(status, sizeof status, "Step %u: wrong data", unsigned(at + 1));
            steps = nullptr;
          }
        }
      }
    }
    arc::clear(0);
    arc::text("Cloud Database", 3, 6, 7);
    arc::text(status, 3, 23, 7);
    arc::text(steps ? "B: cancel" : "A: private  B: shared", 3, 42, 7);
    arc::endFrame();
  }
  db.cancel();
  return 0;
}

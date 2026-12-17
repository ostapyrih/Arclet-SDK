#include <arclet/database.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr char kCollection[] = "diagnostics", kKey[] = "device-demo";
// JSONB may normalize key order and whitespace; use one canonical string field.
constexpr char kObject[] = "{\"proof\": \"Arclet SDK payload: "
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"
  "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+\"}";
static_assert(sizeof kObject > ARC_LOCAL_MAX);
enum Step { Idle, Prior, Discard, Writing, ReadBack, Compare };
}

extern "C" int game_main(const SystemApi *sys) {
  if (sys->gfx_begin(sys->display_class()==ARC_DISPLAY_MONO ? ARC_GFX_MONO : ARC_GFX_COLOR16)) return -1;
  arc::Database db;
  arc::frameRate(30);
  arc::font(ARC_FONT_SMALL);
  char status[32] = "A: verify Database";
  Step step = Idle;
  uint64_t revision = 0;
  size_t offset = 0;
  bool matched = true;
  if (!db.available()) {
    strcpy(status,"Cloud Data unavailable");
    sys->log("Cloud Database Demo: no trusted Database transport; no requests");
  }
  const auto error = [&](int32_t code) {
    snprintf(status,sizeof status,"Database error %ld",(long)code);
    step = Idle;
  };
  const auto writeRecord = [&](uint64_t prior) {
    int32_t result = db.put(kCollection,kKey,1,prior,kObject,sizeof kObject-1);
    if (result) error(result);
    else { step = Writing; strcpy(status,"Writing JSON..."); }
  };
  while (arc::running()) {
    arc::nextFrame();
    if (arc::pressed(ARC_BTN_B) && step != Idle) {
      db.cancel(); step = Idle; strcpy(status,"Cancelled");
    }
    if (step==Idle && db.available() && arc::pressed(ARC_BTN_A)) {
      const auto code = db.get(kCollection,kKey);
      if (code) error(code);
      else { step = Prior; strcpy(status,"Reading revision..."); }
    }
    if (step==Prior || step==Writing || step==ReadBack) {
      int32_t code = db.poll();
      if (step==Prior && code==404) writeRecord(0);
      else if (step==Prior && code==200) {
        revision=db.result.revision; step=Discard;
      } else if (step==Writing && code==204) {
        revision=db.result.revision;
        const auto result = db.get(kCollection,kKey);
        if (result) error(result);
        else { step=ReadBack; strcpy(status,"Reading database..."); }
      } else if (step==ReadBack && code==200) {
        offset=0; matched=db.result.revision==revision && db.result.schema==1;
        step=Compare;
      } else if (code) error(code);
    }
    if (step==Discard || step==Compare) {
      char chunk[96]{};
      const auto n = db.read(chunk,sizeof chunk);
      if (n < 0) error(n);
      else if (step==Compare) {
        if (offset+size_t(n)>sizeof kObject-1 || memcmp(chunk,kObject+offset,size_t(n))) matched=false;
        offset+=size_t(n);
        if (!db.busy()) {
          matched=matched && offset==sizeof kObject-1;
          strcpy(status,matched?"Database OK":"Readback mismatch");
          step=Idle;
        }
      } else if (!db.busy()) writeRecord(revision);
    }
    arc::clear(0);
    arc::text("Cloud Database",3,6,7);
    arc::text(status,3,23,7);
    arc::text("A: test  B: cancel",3,42,7);
    arc::endFrame();
  }
  db.cancel();
  return 0;
}

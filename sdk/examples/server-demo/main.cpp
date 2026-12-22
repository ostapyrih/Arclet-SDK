#include <arclet/database.h>
#include <arclet/services.h>
#include <stdio.h>
#include <string.h>

// A sends a finished round to the server and shows what it saved.
extern "C" int game_main(const ArcSys *sys) {
  if (arc::openCanvas() != 0) return -1;
  arc::frameRate(30);
  arc::font(ARC_FONT_SMALL);
  arc::Database db;
  arc::Services server;
  char status[32] = "Connecting...", nonce[13]{};
  // Opening Database once tells Arclet Network which build of the game is running. There
  // is nothing to read here, so "missing" is a success too.
  bool opening = db.get("records", "all") == 0, ready = false;
  if (!opening) strcpy(status, "Cloud unavailable");
  int points = 0;
  while (arc::running()) {
    arc::nextFrame();
    if (opening) {
      if (const int code = db.poll()) {
        opening = false;
        ready = code == 200 || code == 404;
        db.cancel();
        if (ready) strcpy(status, "A: finish a round");
        else snprintf(status, sizeof status, "Error %d", code);
      }
    } else if (server.busy()) {
      const int code = server.poll();
      struct { int best, record; } score;
      if (code == 200 && server.result.count == sizeof score) {
        memcpy(&score, server.value(), sizeof score);
        snprintf(status, sizeof status, "Best %d, record %d", score.best, score.record);
      } else if (code) snprintf(status, sizeof status, "Error %d", code);
    } else if (ready && arc::pressed(ARC_BTN_A)) {
      points = int(sys->core->random32() % 1000);
      // After a lost reply, repeat the call with the same nonce: it is saved once.
      snprintf(nonce, sizeof nonce, "r%08lx", (unsigned long)sys->core->random32());
      strcpy(status, server.rpc("finish", nonce, &points, sizeof points) ? "Saving..." : "Sign in online");
    }
    arc::clear(0);
    char line[24];
    snprintf(line, sizeof line, "Round: %d", points);
    arc::text(line, 2, 8, 7);
    arc::text(status, 2, 24, 7);
    arc::endFrame();
  }
  return 0;
}

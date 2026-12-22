#include <arclet/cloud_server.h>

// The game reports a round and the server decides what to save. Players can read these
// collections, but their rules allow no player to write them.
struct Score { int best, record; };

static arc::Task finish(arc::Call &call) {
  int points;
  if (!call.read(points) || points < 0 || points > 1000) co_return;  // refused

  arc::Document<128> mine, record;
  auto got = co_await arc::database.get("progress", "me", mine);
  if (!got && !got.missing()) co_return;
  if (points > mine.integer("best", -1)) mine.set("best", points);
  mine.set("rounds", mine.integer("rounds") + 1);
  if (!co_await arc::database.put("progress", "me", mine)) co_return;

  auto top = co_await arc::database.get("records", "all", record);
  if (!top && !top.missing()) co_return;
  if (points > record.integer("score", -1)) {
    record.set("score", points);
    record.set("player", call.account);
    // Two players may finish at once: only one writes over this revision, and the other
    // call is refused whole, so the game sends it again.
    if (!co_await arc::database.put("records", "all", record).at(top.revision)) co_return;
  }
  call.reply(Score{int(mine.integer("best")), int(record.integer("score"))});
}

ARC_SERVER_CALL(call) {
  if (call.is("finish")) return finish(call);
  return {};
}

int arc_event(int, int, int) { return 0; }  // this game has no matches

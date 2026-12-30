/* What a program that shows the game's online play is told (plan 278): a
   friend who never comes into a game is not waited for without an end, a game
   that is over is told as over, and a failure says why. */
#include "../src/net/online_play.hpp"

#include <cstdio>

namespace {

using x2::net::Friends;
using x2::net::OnlineFacts;
using x2::net::OnlinePlay;
using x2::net::OnlineView;
using State = OnlineView::State;
using Stage = Friends::Stage;

int failures = 0;

void check(const char *what, bool ok) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    failures++;
  }
}

OnlineFacts at(Stage stage, bool hosting) {
  OnlineFacts facts;
  facts.friends.stage = stage;
  facts.friends.hosting = hosting;
  return facts;
}

} // namespace

int main() {
  {
    OnlinePlay play;
    OnlineFacts host = at(Stage::Waiting, true);
    host.friends.code = "XMI 1";
    host.in_level = true;
    check("a host in its level gives the code",
          play.follow(host, 0.0) == OnlineView{.state = State::Waiting,
                                               .code = "XMI 1",
                                               .players = 1});
    OnlineFacts game = at(Stage::Connected, true);
    game.moving = true;
    check("the friend is on the way",
          play.follow(game, 1.0).state == State::Connecting);
    game.moving = false;
    game.in_level = true;
    game.players = 2;
    check("two play", play.follow(game, 20.0) ==
                          OnlineView{.state = State::Playing, .players = 2});
    game.players = 1;
    check("the friend left: over, and no failure",
          play.follow(game, 400.0) == OnlineView{.state = State::Ended});
    check("another code begins anew",
          play.follow(host, 401.0).state == State::Waiting);
    check("and the last game is not told again",
          play.follow(at(Stage::Connected, true), 402.0).state ==
              State::Connecting);
  }
  {
    OnlinePlay play;
    const OnlineFacts here = at(Stage::Connected, false);
    check("the host's game is waited for",
          play.follow(here, 10.0).state == State::Connecting);
    const OnlineView late = play.follow(here, 11.0 + OnlinePlay::kGameSeconds);
    check("but not without an end",
          late.state == State::Ended && !late.failure.empty() && late.retry);
    OnlineFacts older = here;
    older.problem = "The friend's game is older.";
    check("another version is said at once",
          play.follow(older, 12.0) ==
              OnlineView{.state = State::Ended,
                         .failure = "The friend's game is older."});
  }
  {
    OnlinePlay play;
    OnlineFacts failed = at(Stage::Failed, false);
    failed.friends.problem = "no way through to the other machine";
    check("a failed meeting is a sentence",
          play.follow(failed, 0.0) ==
              OnlineView{.state = State::Ended,
                         .failure = "No way through to the other machine.",
                         .retry = true});
  }
  std::printf("%d failure(s)\n", failures);
  return failures != 0;
}

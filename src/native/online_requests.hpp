#ifndef X2_ONLINE_REQUESTS_HPP
#define X2_ONLINE_REQUESTS_HPP

#include "../net/online_play.hpp"

#include "x86rt.h"

#include <cstdint>
#include <string>

/* A game with a friend asked for from outside the game's menus (plan 278):
   host, join and leave, with no menu on the way. Hosting goes into the newest
   save, or New Game without one; a level that is being played is left only
   when the player says so in the game's own quit question.

   Everything runs on the guest's thread, or before the guest starts. */
namespace x2::lan {

class OnlineRequests {
public:
  /* False with the reason, for the player. */
  bool host(std::string &error);
  bool join(const std::string &code, std::string &error);
  bool leave(std::string &error);

  /* The guest's input thread, once per poll, after the coordinator's. */
  void poll(const CPU &cpu, double now);
  /* The guest's thread: the quit question was answered with yes. */
  void leaving_level() { left_ = true; }

  const net::OnlineView &online() const { return view_; }
  /* In a network session, a lobby too, however it was begun. */
  bool in_session() const { return players_ != 0u; }

private:
  void ask();
  void follow_question(const CPU &cpu, double now);
  void end_question();
  void look();

  net::OnlinePlay play_;
  net::OnlineView view_;
  /* As of the last poll. */
  std::uint32_t players_ = 0;
  bool in_level_ = false;
  bool moving_ = false;
  double now_ = 0.0;
  /* Into a level as soon as the main menu is there. */
  bool start_level_ = false;

  /* This copy left; its players go once the session notices. */
  bool leaving_ = false;

  /* The quit question, before another's game is joined. */
  bool asked_ = false;
  bool question_queued_ = false;
  bool question_seen_ = false;
  bool left_ = false;
  /* When the question was asked, then when it was last up. */
  double asked_at_ = 0.0;
  /* The code to join with once the level is left. */
  std::string code_;
  /* The player stayed in the level instead. */
  bool stayed_ = false;
};

OnlineRequests &online_requests();

} // namespace x2::lan

#endif

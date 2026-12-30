#ifndef X2_ONLINE_PLAY_HPP
#define X2_ONLINE_PLAY_HPP

#include "friends.hpp"

#include <cstdint>
#include <string>

/* Where a game with a friend by code stands, told in one line to a program
   that shows it: from making a code to the end of the game. */
namespace x2::net {

/* A few words of a menu row as a sentence. */
std::string sentence(std::string words);

struct OnlineView {
  enum class State : std::uint8_t {
    Idle,
    Waiting,    // for a friend; the host may play on meanwhile
    Connecting, // a friend is on the way, or this machine to one
    Playing,
    Ended, // told until the next one
  };
  State state = State::Idle;
  /* The code to give to the friend. */
  std::string code;
  std::uint32_t players = 0;
  /* Why it ended, for the player; the same again may work. */
  std::string failure;
  bool retry = false;

  bool operator==(const OnlineView &) const = default;
};

struct OnlineFacts {
  Friends::Shown friends;
  /* In the network session, this machine counted; none outside one. */
  std::uint32_t players = 0;
  /* A level is loaded and no lobby is open. */
  bool in_level = false;
  /* A lobby is being opened, joined or gone back to. */
  bool moving = false;
  /* The player is asked whether to leave the level that is being played. */
  bool asking = false;
  /* Why there is no game with the friend who came, or nothing. */
  std::string problem;
  bool problem_passes = false;
};

class OnlinePlay {
public:
  /* A friend is here and no game with them begins: longer than the opening of
     a new game takes, and never without an end. */
  static constexpr double kGameSeconds = 300.0;

  OnlineView follow(const OnlineFacts &facts, double now);
  /* The player left, or begins anew. */
  void forget() { *this = {}; }

private:
  bool played_ = false;
  double friend_since_ = -1.0;
};

} // namespace x2::net

#endif

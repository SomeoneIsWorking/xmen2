#ifndef X2_LAN_PRESENCE_POLICY_HPP
#define X2_LAN_PRESENCE_POLICY_HPP

/*
 * What this machine announces, and what it has heard (issue #188).
 *
 * Pure decisions over facts the runtime reads from the game, so every rule
 * is tested without a guest: whether the loaded map is a campaign map, what
 * phase (if any) to announce, and which announcing peers are still alive.
 */

#include "lan_presence_protocol.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x2::net::presence {

/* A map a saved campaign can resume in: the story acts and the briefings
   between them. The front end, the Danger Room, versus, and bonus maps are
   not campaigns. Case-insensitive, as the engine's own map compares are. */
bool is_campaign_map(std::string_view map);
/* The scene behind the main menu, where nobody is playing. */
bool is_front_end_map(std::string_view map);

struct LocalFacts {
  /* The path of the last map that loaded successfully. */
  std::string map;
  /* This machine joined the network session through another's lobby. */
  bool client = false;
  /* This machine's host room is up: it hosts a lobby, whoever opened it. */
  bool hosting_lobby = false;
  /* Part way through a re-form or a join, or waiting for a host's lobby. */
  bool directing = false;
  /* Players in the network session; none outside one. */
  uint8_t session_players = 0u;
};

/* The Announce this machine makes, or none while it is not joinable: at the
   front end, a client of someone else, or part way through a re-form. */
std::optional<Announce> local_announce(const LocalFacts &facts,
                                       const std::string &name);

/* How the network session a machine played in as a client came to empty. */
struct SessionEnd {
  /* The last map that loaded successfully. */
  std::string map;
  /* This machine joined that session through another's lobby. */
  bool client = false;
  /* It still knows which host that was. */
  bool knows_host = false;
  /* It is already waiting for a host's lobby, or directing a re-form. */
  bool busy = false;
  /* The player left: the quit dialog's Yes ran mainMenuExit(). */
  bool left_by_choice = false;
};

/* Should this machine wait for the host's lobby and walk back in? Only when
   the host left it behind mid-level -- a re-form for a drop-in, or a crash.
   A player who chose to quit stays at the main menu. */
bool should_follow_host(const SessionEnd &end);

/* A machine whose player and another met by code, and what it is doing. */
struct FriendWait {
  /* A friend came by code, and no game was entered since. */
  bool met = false;
  /* A map to play in is loaded. */
  bool playing = false;
  /* In a lobby of its own or another's. */
  bool in_lobby = false;
  /* Joining already, or directing a re-form. */
  bool busy = false;
};

/* Should this machine go into a friend's game as soon as there is one? They
   exchanged a code to play together, so whoever starts a game first has the
   other in it. */
bool should_join_friend(const FriendWait &wait);

/* Whether a friend by code has a version this machine can play with. */
enum class FriendVersion : uint8_t { Same, Older, Newer };

/* What was heard since the last friend came by code. */
struct FriendHeard {
  double since = 0.0;
  /* Something in this machine's version. */
  bool same = false;
  /* The version of something in another one. */
  std::optional<uint8_t> other;
};

/* A friend's machine says at once that it is there. Before version 2 it did so
   only with a game to announce, so one that stays silent is older. */
inline constexpr double kFriendSilentSeconds = 15.0;
FriendVersion friend_version(const FriendHeard &heard, double now);

struct Peer {
  uint64_t instance = 0u;
  Announce announce;
  double heard = 0.0;
  /* A friend by code, not a machine on the LAN. */
  bool is_friend = false;
};

class PeerTable {
public:
  /* A peer silent this long has gone (three missed announcements). */
  static constexpr double kExpirySeconds = 3.5;

  /* Far more games than one network plays; one past them is not listed. */
  static constexpr size_t kMaxPeers = 64u;

  /* Record an Announce. True when the visible list changed. */
  bool heard(uint64_t instance, const Announce &announce, double now,
             bool is_friend = false);

  /* Forget silent peers. True when the visible list changed. */
  bool expire(double now);

  /* Oldest-heard first, so a row does not jump between two hosts. */
  const std::vector<Peer> &peers() const { return peers_; }

  const Peer *find(uint64_t instance) const;

private:
  std::vector<Peer> peers_;
};

} // namespace x2::net::presence

#endif

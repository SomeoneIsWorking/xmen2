#ifndef X2_FRIEND_MODS_HPP
#define X2_FRIEND_MODS_HPP

#include "../mods/mod_library.hpp"
#include "../net/mod_share.hpp"

#include "x86rt.h"

#include <cstdint>
#include <future>
#include <map>
#include <optional>
#include <string>
#include <vector>

/* Two copies in one game read the same files (plan 286). Before a friend's
   game is joined, the mods it is played with are compared with the ones here;
   missing ones are fetched when the player says so, and the friend's set is
   played until this copy is back at the main menu.

   Everything is for the guest's thread; reading and copying files is done on
   others. */
namespace x2::lan {

class FriendMods {
public:
  explicit FriendMods(std::uint64_t instance) : share_(instance) {}

  void start(net::FriendRoute *friends);
  /* Any thread. */
  bool running() const { return share_.running(); }

  /* Once per poll; `playing`: a level is up, which ends what was begun. */
  void poll(const CPU &cpu, double now, bool playing);

  /* The game of the copy `host`, whose player is `name`, is to be joined. */
  void begin(std::uint64_t host, const std::string &name, double now);
  enum class Step : std::uint8_t {
    None,    /* nothing is to be joined, or all is ready for it */
    Working, /* not yet */
    Refused, /* it is not joined; problem() says why */
  };
  Step step() const;
  /* The player chose the row that words() names. */
  void stop();
  /* What a menu row offers now; empty when nothing takes long enough. */
  std::string words() const;
  /* For the player; empty when the player said no. */
  const std::string &problem() const { return problem_; }
  /* A refusal was told. */
  void forget() { at_ = At::Nowhere; }
  /* The friend's game is over: from the next game on, the player's own. */
  void end();

private:
  enum class At : std::uint8_t {
    Nowhere,
    Hearing,   /* what the friend plays with */
    Listing,   /* fetching the names of it */
    Looking,   /* which of it is here */
    Asking,    /* the player, about the rest */
    Manifests, /* fetching what those hold */
    Files,     /* and then that */
    Putting,   /* into the library */
    Refused,
  };
  struct Own {
    mods::Digest played{};
    mods::Bytes document;
    net::ModShare::Things things;
  };
  using Here = std::map<mods::Digest, std::string>;
  struct Put {
    Here here;
    std::string why;
  };

  void offer_own();
  void refuse(std::string why);
  /* True once the fetch that runs is complete. */
  bool fetched();
  void hear(double now);
  void list();
  void look();
  void ask(const CPU &cpu);
  void tell(const CPU &cpu);
  void read_manifests();
  void put_in_place();
  void play(const CPU &cpu);
  std::string missing_names() const;

  net::ModShare share_;

  /* What this copy plays with, as it was told last. */
  std::future<Own> own_job_;
  std::optional<mods::Digest> own_;
  std::optional<unsigned> own_number_;
  bool own_offered_ = false;

  At at_ = At::Nowhere;
  std::uint64_t host_ = 0u;
  std::string name_;
  double since_ = 0.0;
  std::string problem_;
  /* The problem while the player has not been shown it. */
  std::string untold_;
  mods::Digest document_{};
  mods::ModSet set_;
  std::future<Here> here_job_;
  /* The mods of this copy's library, by what they hold. */
  Here here_;
  std::vector<mods::SharedMod> missing_;
  std::vector<mods::Manifest> manifests_;
  std::future<Put> put_job_;
  bool asked_ = false;
  bool friends_set_ = false;
};

} // namespace x2::lan

#endif

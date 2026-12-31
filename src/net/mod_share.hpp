#ifndef X2_MOD_SHARE_HPP
#define X2_MOD_SHARE_HPP

#include "mod_download.hpp"
#include "udp_broadcast_socket.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

/* Tells the other copies which mods this game is played with, gives them what
   may be given, and fetches from one of them (plan 286). The socket is a
   thread's own; every call here is for any thread. */
namespace x2::net {

class ModShare {
public:
  /* What `digest` names here: bytes in memory, or a file. */
  struct Thing {
    std::variant<mods::Bytes, std::filesystem::path> content;
    std::uint64_t size = 0u;
  };
  using Things = std::map<mods::Digest, Thing>;

  explicit ModShare(std::uint64_t instance) : instance_(instance) {}
  ~ModShare() { stop(); }
  ModShare(const ModShare &) = delete;
  ModShare &operator=(const ModShare &) = delete;

  /* False with the reason when there is no socket. */
  bool start(FriendRoute *friends, std::string &error);
  void stop();
  bool running() const { return running_; }

  /* From now on this game is played with `played`, named by `document`, which
     is given to all, and `things` too. */
  void offer(const mods::Digest &played, mods::Bytes document, Things things);

  struct Played {
    mods::Digest played{};
    mods::Digest document{};
    std::uint32_t document_size = 0u;
  };
  /* What the copy `instance` said last. */
  std::optional<Played> heard(std::uint64_t instance) const;

  /* Fetches from that copy into `folder`; an earlier fetch ends. */
  void fetch(std::uint64_t instance, std::filesystem::path folder,
             const std::vector<Wanted> &wanted);
  void stop_fetching();
  struct Progress {
    bool done = false;
    std::string failure;
    std::uint64_t bytes = 0u;
    std::uint64_t total = 0u;
  };
  /* Nothing while nothing is fetched. */
  std::optional<Progress> progress() const;

private:
  struct Peer {
    lucent::net::Endpoint at;
    Played played;
  };

  void run();
  /* Whether anything came. */
  bool receive(double now);
  void answer(const lucent::net::Endpoint &to, const mod_share::Get &get);
  void send(const lucent::net::Endpoint &to, const mod_share::Message &message);

  const std::uint64_t instance_;
  BroadcastSocket socket_;
  std::atomic<bool> running_{false};
  std::thread thread_;

  mutable std::mutex mutex_;
  std::optional<mod_share::Here> here_;
  Things things_;
  std::map<std::uint64_t, Peer> peers_;
  std::unique_ptr<ModDownload> download_;
  lucent::net::Endpoint from_;
};

} // namespace x2::net

#endif

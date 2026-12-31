#include "lan_coordinator.hpp"
#include "map_path.hpp"

#include "../config/settings_store.h"
#include "../net/lan_access.hpp"
#include "guest_call.hpp"
#include "lan_session_director.hpp"
#include "retail_front_end.hpp"
#include "retail_net_session.hpp"
#include "shell32.h"

#include "continue_runtime.h"
#include "winsock_host.h"
#include "winsock_resolve.h"
#include "x2_log.h"
#include <lucent/cvar_c.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

namespace x2::lan {
namespace {

namespace presence = net::presence;

/* The retail session seats four. */
inline constexpr uint8_t kMaxPlayers = 4u;
/* A request is a datagram; repeat it until the host's lobby is heard. */
inline constexpr double kRequestRepeatSeconds = 2.0;
/* A re-form leaves a level and walks four menus; far longer means it failed
   on the host, and the host's own log names why. */
inline constexpr double kJoinGiveUpSeconds = 90.0;
inline constexpr size_t kHostNameBytes = 64u;

uint64_t random_instance() {
  std::random_device entropy;
  return (static_cast<uint64_t>(entropy()) << 32u) | entropy();
}

std::string machine_name() {
  std::string name(kHostNameBytes, '\0');
  if (!x2::native::winsock_host_name(name.data(), name.size())) {
    return "X-Men Legends II";
  }
  name.resize(name.find('\0') == std::string::npos ? name.size()
                                                   : name.find('\0'));
  return name.empty() ? "X-Men Legends II" : name;
}

const char *phase_name(presence::Phase phase) {
  switch (phase) {
  case presence::Phase::Playing:
    return "playing";
  case presence::Phase::Lobby:
    return "lobby";
  case presence::Phase::NetworkGame:
    return "network game";
  }
  return "unknown";
}

} // namespace

Coordinator::Coordinator()
    : friends_([this](uint16_t port) {
        return (port == presence::kPort && presence_open_) ||
               (port == net::mod_share::kPort && mods_.running()) ||
               native::winsock_datagram_port_open(port) != 0;
      }),
      presence_(random_instance()), name_(machine_name()) {}

void Coordinator::map_loaded(uint32_t map, bool succeeded) {
  if (succeeded && map) {
    map_ = native::map_path(map);
    in_campaign_ = presence::is_campaign_map(map_);
    playing_ = !presence::is_front_end_map(map_);
  }
}

void Coordinator::start_presence() {
  started_ = true;
  native::winsock_set_friends(friends_.route());
  presence_.set_friends(friends_.route());
  if (lucent_cvar_flag("lan.presence", 1) == 0) {
    x2_log_info("lan: presence is off: lan.presence=0");
    set_status("presence off: lan.presence=0");
    return;
  }
  if (!presence_.start()) {
    x2_log_info("lan: presence is off: %s", presence_.error().c_str());
    set_status("presence off: " + presence_.error());
    return;
  }
  presence_open_ = true;
  mods_.start(friends_.route());
  x2_log_info("lan: presence on UDP %u as \"%s\"", presence::kPort,
              name_.c_str());
}

presence::LocalFacts Coordinator::read_facts(const CPU &cpu) {
  const retail::NetSession session(cpu);
  const SessionDirector &director = session_director();
  presence::LocalFacts facts;
  facts.map = map_;
  facts.hosting_lobby = director.menu() == "host";
  facts.session_players = static_cast<uint8_t>(session.player_count());
  if (director.menu() == "host") {
    lobby_role_ = LobbyRole::Host;
  } else if (director.menu() == "join") {
    lobby_role_ = LobbyRole::Client;
  }
  facts.client = lobby_role_ == LobbyRole::Client;
  return facts;
}

void Coordinator::follow_lost_host(const presence::LocalFacts &facts,
                                   double now) {
  if (facts.session_players != 0u) {
    return;
  }
  const bool lost = presence::should_follow_host(
      {facts.map, lobby_role_ == LobbyRole::Client, joined_.has_value(),
       pending_.has_value() || session_director().directing(),
       left_by_choice_});
  if (left_by_choice_ && lobby_role_ == LobbyRole::Client && joined_) {
    x2_log_info("lan: left \"%s\" by choice; not rejoining",
                joined_->name.c_str());
  }
  lobby_role_ = LobbyRole::None;
  left_by_choice_ = false;
  if (!lost) {
    return;
  }
  pending_ = joined_;
  pending_asks_ = false;
  pending_since_ = now;
  x2_log_info("lan: lost \"%s\" mid-game; rejoining when its lobby opens",
              pending_->name.c_str());
}

void Coordinator::left_by_choice(const CPU &cpu) {
  /* A client whose host already went is answering the lost-connection
     dialog, whose way out runs the same script: its session is empty. */
  if (retail::NetSession(cpu).player_count() != 0u) {
    left_by_choice_ = true;
  }
}

void Coordinator::report_socket_error() {
  if (presence_.error() != reported_error_) {
    reported_error_ = presence_.error();
    if (!reported_error_.empty()) {
      x2_log_error("lan: presence socket: %s", reported_error_.c_str());
    }
  }
}

void Coordinator::answer_join_requests(
    const std::vector<uint64_t> &requesters, const presence::LocalFacts &facts,
    const std::optional<presence::Announce> &local) {
  if (requesters.empty()) {
    return;
  }
  SessionDirector &director = session_director();
  /* A re-form under way, or its open lobby: a machine that asks now is one
     more player to wait for, however many asked in the same poll. */
  if (director.hosting()) {
    const size_t known = requesters_.size();
    requesters_.insert(requesters.begin(), requesters.end());
    if (requesters_.size() != known) {
      const auto expected =
          static_cast<uint32_t>(reform_present_ + requesters_.size());
      director.expect_players(expected);
      x2_log_info("lan: %zu more player(s) asked to join; the lobby now "
                  "waits for %u",
                  requesters_.size() - known, expected);
    }
    return;
  }
  if (!local) {
    x2_log_info("lan: a join request arrived while this game is not "
                "joinable; ignored");
    return;
  }
  /* Everyone in the game now comes back through the lobby, and so does each
     machine that asked. */
  const uint32_t present =
      local->phase == presence::Phase::NetworkGame ? facts.session_players : 1u;
  const std::set<uint64_t> asked(requesters.begin(), requesters.end());
  const auto expected = static_cast<uint32_t>(present + asked.size());
  if (director.request(SessionDirector::Role::Host, expected)) {
    reform_present_ = present;
    requesters_ = asked;
    x2_log_info("lan: %zu player(s) asked to join; re-forming this %s as a "
                "LAN lobby for %u",
                asked.size(), phase_name(local->phase), expected);
  }
}

const presence::Peer *Coordinator::joinable_peer() const {
  for (const presence::Peer &peer : presence_.peers().peers()) {
    if (peer.announce.players < kMaxPlayers) {
      return &peer;
    }
  }
  return nullptr;
}

void Coordinator::join_chosen() {
  if (pending_ && mods_.step() == FriendMods::Step::Working) {
    mods_.stop();
    return;
  }
  const presence::Peer *peer = joinable_peer();
  if (!peer) {
    x2_log_info("lan: Join chosen, but no LAN game is announced any more");
    return;
  }
  ask_to_join(*peer);
}

void Coordinator::ask_to_join(const presence::Peer &peer) {
  met_friend_ = false;
  game_problem_.clear();
  pending_ = Host{peer.instance, peer.announce.name};
  pending_asks_ = true;
  pending_since_ = now_;
  next_request_ = now_;
  mods_.begin(peer.instance, peer.announce.name, now_);
  x2_log_info("lan: joining \"%s\" (%s)", pending_->name.c_str(),
              phase_name(peer.announce.phase));
}

void Coordinator::follow_friend_version(
    bool came, const presence::Presence::Heard &heard) {
  if (came) {
    friend_heard_ = {.since = now_};
  }
  if (!presence_open_ || friends_.shown().friends == 0u) {
    friend_version_ = presence::FriendVersion::Same;
    return;
  }
  friend_heard_.same = friend_heard_.same || heard.from_friend;
  if (heard.friend_version) {
    friend_heard_.other = heard.friend_version;
  }
  const presence::FriendVersion version =
      presence::friend_version(friend_heard_, now_);
  if (friend_version_.exchange(version) != version &&
      version != presence::FriendVersion::Same) {
    x2_log_info("lan: %s: the friend's game is %s than this one",
                friend_problem(),
                version == presence::FriendVersion::Older ? "older" : "newer");
  }
}

const char *Coordinator::friend_problem() const {
  switch (friend_version_.load()) {
  case presence::FriendVersion::Older:
    return "Friend must update";
  case presence::FriendVersion::Newer:
    return "Update this game";
  case presence::FriendVersion::Same:
    break;
  }
  return nullptr;
}

void Coordinator::go_online() {
  std::string roots;
  const std::filesystem::path file = lucent_cvar_text("lan.zerotier_roots");
  if (!file.empty()) {
    std::ifstream in{file, std::ios::binary};
    if (!in) {
      x2_log_error("lan: no root set at %s", file.string().c_str());
      return;
    }
    roots.assign(std::istreambuf_iterator<char>{in},
                 std::istreambuf_iterator<char>{});
  }
  friends_.go_online(std::filesystem::path{native::save_dir()} / "zerotier",
                     roots);
}

void Coordinator::leave_friends() {
  friends_.leave();
  met_friend_ = false;
  pending_.reset();
  joined_.reset();
  game_problem_.clear();
}

void Coordinator::follow_friend(const presence::LocalFacts &facts) {
  /* The player started a game of their own, for the friend to come into. */
  met_friend_ = met_friend_ && !playing_ && !facts.hosting_lobby;
  if (!presence::should_join_friend({met_friend_, playing_,
                                     facts.session_players != 0u,
                                     facts.directing})) {
    return;
  }
  for (const presence::Peer &peer : presence_.peers().peers()) {
    if (peer.is_friend && peer.announce.players < kMaxPlayers) {
      ask_to_join(peer);
      return;
    }
  }
}

void Coordinator::follow_pending_join(double now) {
  if (!pending_) {
    return;
  }
  if (mods_.step() == FriendMods::Step::Refused) {
    game_problem_ = mods_.problem();
    mods_.forget();
    pending_.reset();
    return;
  }
  if (mods_.step() == FriendMods::Step::Working) {
    pending_since_ = now;
    return;
  }
  const presence::Peer *host = presence_.peers().find(pending_->instance);
  if (host && host->announce.phase == presence::Phase::Lobby) {
    if (session_director().request(SessionDirector::Role::Join)) {
      x2_log_info("lan: \"%s\" has its lobby open; joining",
                  pending_->name.c_str());
      joined_ = pending_;
      pending_.reset();
    }
    return;
  }
  if (now - pending_since_ > kJoinGiveUpSeconds) {
    x2_log_error("lan: \"%s\" did not open its lobby within %.0f s; the "
                 "join is abandoned",
                 pending_->name.c_str(), kJoinGiveUpSeconds);
    game_problem_ = "The friend's game did not open";
    pending_.reset();
    return;
  }
  if (pending_asks_ && now >= next_request_) {
    next_request_ = now + kRequestRepeatSeconds;
    presence_.request_join(pending_->instance);
  }
}

void Coordinator::refresh_label(const CPU &cpu) {
  if (pending_) {
    label_ = mods_.words();
    if (label_.empty()) {
      label_ = "Joining " + pending_->name + "...";
    }
  } else if (const presence::Peer *peer = joinable_peer()) {
    label_ = "Join " + peer->announce.name;
  } else if (met_friend_) {
    label_ = friend_problem() ? friend_problem() : "Waiting for friend";
  } else {
    label_.clear();
  }
  if (label_ == shown_label_) {
    return;
  }
  if (retail::FrontEnd::active_menu(cpu) != "main") {
    return;
  }
  shown_label_ = label_;
  CPU call = cpu;
  x2::native::main_menu_refresh(&call,
                                retail::FrontEnd::active_menu_object(cpu));
}

bool Coordinator::in_campaign() const { return in_campaign_; }

const char *Coordinator::join_label() const {
  return label_.empty() ? nullptr : label_.c_str();
}

void Coordinator::poll(const CPU &cpu, double now) {
  now_ = now;
  net::lan_set_open(config::settings_store()->lan_games != 0u);
  if (!started_) {
    start_presence();
  }
  const bool friend_came = friends_.poll();
  met_friend_ = friend_came || met_friend_;
  if (friend_came) {
    game_problem_.clear();
  }
  session_director().poll(cpu, now);
  if (session_director().take_failure()) {
    game_problem_ = "The online game did not begin";
  }
  presence::LocalFacts facts = read_facts(cpu);
  follow_lost_host(facts, now);
  facts.directing = session_director().directing() || pending_.has_value();
  const auto local = presence::local_announce(facts, name_);
  const auto heard = presence_.poll(now, local, friends_.shown().friends != 0u);
  follow_friend_version(friend_came, heard);
  report_socket_error();
  nat_.poll(cpu, now, heard.rendezvous, presence_);
  answer_join_requests(heard.join_requesters, facts, local);
  follow_friend(facts);
  mods_.poll(cpu, now, playing_);
  follow_pending_join(now);
  /* What held when this poll began: the director takes up a join asked for
     above on its next one. */
  if (!playing_ && !pending_ && !facts.directing &&
      facts.session_players == 0u) {
    mods_.end();
  }
  refresh_label(cpu);
  set_status(describe(facts, local));
}

std::string
Coordinator::describe(const presence::LocalFacts &facts,
                      const std::optional<presence::Announce> &local) const {
  std::string text = "presence: ";
  text += local ? phase_name(local->phase) : "not announced";
  text += "; " + std::to_string(presence_.peers().peers().size()) +
          " LAN game(s) heard";
  if (!label_.empty()) {
    text += "; row \"" + label_ + "\"";
  }
  if (friend_problem()) {
    text += std::string{"; "} + friend_problem();
  }
  text += "\nfacts: map \"" + facts.map + "\", client " +
          std::to_string(facts.client) + ", session players " +
          std::to_string(facts.session_players);
  return text;
}

void Coordinator::set_status(std::string text) {
  std::lock_guard lock(status_mutex_);
  status_ = std::move(text);
}

std::string Coordinator::status() const {
  std::lock_guard lock(status_mutex_);
  return status_;
}

namespace {
Coordinator g_coordinator;
} // namespace

Coordinator &coordinator() { return g_coordinator; }

} // namespace x2::lan

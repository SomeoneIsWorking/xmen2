#include "opensu_link.hpp"

#ifdef X2_OPENSU

#include "game_update.hpp"
#include "online_requests.hpp"

#include <port.hpp>

#include <optional>
#include <string>

namespace x2::native {
namespace {

using net::OnlineView;
using opensu::port::Online;
using opensu::port::Refused;

Online::State state_of(OnlineView::State state) {
  switch (state) {
  case OnlineView::State::Idle:
    return Online::State::Idle;
  case OnlineView::State::Waiting:
    return Online::State::Waiting;
  case OnlineView::State::Connecting:
    return Online::State::Connecting;
  case OnlineView::State::Playing:
    return Online::State::Playing;
  case OnlineView::State::Ended:
    break;
  }
  return Online::State::Ended;
}

/* What was told last, so that openSU is told of each change once. */
OnlineView g_told;
std::optional<opensu::port::Link> g_link;

Online online() {
  g_told = lan::online_requests().online();
  return {.state = state_of(g_told.state),
          .code = g_told.code,
          .players = static_cast<int>(g_told.players),
          .failure = g_told.failure,
          .retry = g_told.retry};
}

opensu::port::Port port() {
  const std::string version = game_update_own_version();
  opensu::port::Port port;
  port.name = "X-Men Legends II";
  port.version = version.empty() ? "development" : version;
  port.online = online;
  port.host = [] {
    if (std::string error; !lan::online_requests().host(error)) {
      throw Refused{net::sentence(error)};
    }
  };
  port.join = [](const std::string &code) {
    if (std::string error; !lan::online_requests().join(code, error)) {
      throw Refused{net::sentence(error)};
    }
  };
  port.leave = [] {
    if (std::string error; !lan::online_requests().leave(error)) {
      throw Refused{net::sentence(error)};
    }
  };
  /* Mods are other people's work, and the game itself is the player's. */
  port.share = [] { return opensu::port::Share{}; };
  return port;
}

} // namespace

void opensu_link_begin() {
  g_link.emplace(port());
  g_link->poll();
}

void opensu_link_poll() {
  if (!g_link) {
    return;
  }
  g_link->poll();
  if (!(lan::online_requests().online() == g_told)) {
    g_told = lan::online_requests().online();
    g_link->onlineChanged();
  }
}

} // namespace x2::native

#else

namespace x2::native {
void opensu_link_begin() {}
void opensu_link_poll() {}
} // namespace x2::native

#endif

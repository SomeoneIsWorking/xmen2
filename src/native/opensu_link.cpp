#include "opensu_link.hpp"

#ifdef X2_OPENSU

#include "../config/environment.h"
#include "config_directory.h"
#include "game_update.hpp"
#include "mod_session.hpp"
#include "mods_page.hpp"
#include "online_requests.hpp"
#include "suspended_game.h"

#include <port.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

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
unsigned g_mods_told = 0;
/* Why it could not be suspended when that was last looked at. */
std::string g_refusal_told;
std::optional<opensu::port::Link> g_link;

/* How the game takes mods, for an openSU that adds them while the game is
   closed (its sdk/port/mods.schema.json). The menu entry names the file, and
   nothing in an AppImage can be named there, so it lies beside the mods. */
constexpr const char *kModsDescription = R"({
  "mods": 1,
  "folder": { "in": "config", "path": "xmen2/mods" },
  "files": [".zip", ".7z"],
  "unpacked": true
}
)";

void describe_mods() {
  const char *own = x2::config::config_directory();
  if (own == nullptr || mods::mods_folder() != std::string(own) + "/mods") {
    return;
  }
  std::error_code failed;
  std::filesystem::create_directories(own, failed);
  std::ofstream(std::filesystem::path(own) / "opensu-mods.json")
      << kModsDescription;
}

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
  port.mods = [] {
    std::vector<opensu::port::Mod> mods;
    for (ModInFolder &mod : mods_in_folder()) {
      mods.push_back({.id = std::move(mod.id),
                      .on = mod.on,
                      .problem = std::move(mod.problem)});
    }
    return mods;
  };
  port.turnMod = [](const std::string &id, bool on) {
    if (!mods_turn(id, on)) {
      throw Refused{"This mod is not there."};
    }
  };
  /* Its quick saves stay the game's own; only suspending is openSU's to ask. */
  port.saves = [] {
    g_refusal_told = suspended_game_refusal();
    opensu::port::Saves saves;
    saves.suspend = g_refusal_told.empty();
    saves.reason = g_refusal_told;
    return saves;
  };
  port.suspend = [] {
    suspended_game_ask([](const std::string &refused) {
      g_link->suspendDone(refused);
      if (refused.empty()) {
        suspended_game_close();
      }
    });
  };
  port.resume = [] {
    suspended_game_resume(
        true, [](const std::string &refused) { g_link->resumeDone(refused); });
  };
  return port;
}

} // namespace

void opensu_link_begin() {
  describe_mods();
  /* Started by openSU, the game goes on only when openSU says so. */
  if (x2::config::config_override_get(
          x2::config::ConfigOverride::OpenSuSocket) != nullptr) {
    suspended_game_resume(false, {});
  }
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
  if (suspended_game_refusal() != g_refusal_told) {
    g_link->savesChanged();
  }
  if (const unsigned now = mods_page_changes(); now != g_mods_told) {
    g_mods_told = now;
    g_link->modsChanged();
  }
}

} // namespace x2::native

#else

namespace x2::native {
void opensu_link_begin() {}
void opensu_link_poll() {}
} // namespace x2::native

#endif

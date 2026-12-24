#include "game_update.hpp"

#include "config_directory.h"
#include "game_update_words.hpp"
#include "gpu_device.h"
#include "lan_coordinator.hpp"
#include "settings_store.h"
#include "x2_log.h"

#include <SDL3/SDL.h>
#include <lucent/cvar_c.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string_view>
#include <vector>

namespace x2::native {
namespace {

/* This many pictures in, the game is running. */
constexpr unsigned long kWorkingPictures = 50u;
/* The page is open while it was drawn this short a time ago. */
constexpr auto kPageOpen = std::chrono::milliseconds(500);

constexpr const char *kAsset =
#ifdef _WIN32
    "X-Men-Legends-II-windows-x86_64.zip";
#elif defined(__APPLE__)
    "X-Men-Legends-II-macos-arm64.zip";
#else
    "X-Men-Legends-II-x86_64.AppImage";
#endif

/* Its file name inside a ZIP. */
constexpr const char *kProgram =
#ifdef _WIN32
    "X-Men Legends II.exe";
#else
    "x2native";
#endif

/* Empty for a developer build. */
constexpr const char *kOwnVersion =
    X2_RELEASE_BUILD != 0 ? X2_PRODUCT_VERSION : "";

using Clock = std::chrono::steady_clock;

class GameUpdate {
public:
  void begin() {
    self_update::Options wanted;
    wanted.product = "X-Men Legends II";
    wanted.repository = "SomeoneIsWorking/xmen2";
    wanted.version = X2_PRODUCT_VERSION;
    wanted.asset = kAsset;
    wanted.keys = {X2_UPDATE_KEYS};
    wanted.program = kProgram;
    wanted.state_dir = x2::config::config_directory();
    wanted.release_build = X2_RELEASE_BUILD != 0;
    if (const std::string api = lucent_cvar_text("update.api"); !api.empty()) {
      wanted.api = api;
    }
    updater_ = std::make_unique<self_update::Updater>(std::move(wanted));
    if (x2::config::settings_store()->update_check != 0u) {
      updater_->check_quietly();
    }
  }

  void end() { updater_.reset(); }

  GameUpdateWords words() const {
    return updater_ == nullptr
               ? GameUpdateWords{}
               : game_update_words(updater_->status(), kOwnVersion, playing());
  }

  void page_drawn() { page_at_ = Clock::now(); }

  void choose() {
    if (updater_ == nullptr) {
      return;
    }
    switch (words().act) {
    case GameUpdateAct::Check:
      updater_->check_now();
      break;
    case GameUpdateAct::Install:
      updater_->update();
      break;
    case GameUpdateAct::Restart:
      restart();
      break;
    case GameUpdateAct::None:
      break;
    }
  }

  void service() {
    if (gpu_frames_presented() >= kWorkingPictures) {
      self_update::confirm_started();
    }
    if (updater_ == nullptr || leaving_ ||
        Clock::now() - page_at_ > kPageOpen) {
      return;
    }
    if (words().act == GameUpdateAct::Restart) {
      restart();
    }
  }

private:
  static bool playing() { return x2::lan::coordinator().playing(); }

  void restart() {
    if (leaving_) {
      return;
    }
    leaving_ = true;
    x2_log_info("update: the game closes to start the new version.\n");
    updater_->restart_when_closed();
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
  }

  std::unique_ptr<self_update::Updater> updater_;
  Clock::time_point page_at_{};
  bool leaving_ = false;
};

GameUpdate &game_update() {
  static GameUpdate update;
  return update;
}

/* The AppImage's AppRun adds --appimage by itself. Given to the new version's
   AppImage it is an option of the AppImage runtime, which refuses it. */
std::vector<char *> players_arguments(int argc, char **argv) {
  std::vector<char *> kept;
  std::copy_if(argv, argv + argc, std::back_inserter(kept), [](const char *a) {
    return std::string_view(a) != "--appimage";
  });
  kept.push_back(nullptr);
  return kept;
}

/* Registered first, so it runs once every other end-of-run handler has. The
   new version may take this process's place, which writes no buffer out. */
void finish() {
  game_update().end();
  (void)std::fflush(nullptr);
  self_update::finish(EXIT_SUCCESS);
}

} // namespace

std::optional<int> game_update_startup(int argc, char **argv) {
  std::vector<char *> own = players_arguments(argc, argv);
  if (const auto code = self_update::startup(static_cast<int>(own.size()) - 1,
                                             own.data(), X2_PRODUCT_VERSION)) {
    return code;
  }
  game_update();
  if (std::atexit(finish) != 0) {
    x2_log_error("update: no handler for the end of the run; an update will "
                 "not be installed.\n");
  }
  return std::nullopt;
}

void game_update_begin() { game_update().begin(); }

void game_update_service() { game_update().service(); }

const char *game_update_own_version() { return kOwnVersion; }

bool game_update_offered() { return !self_update::started_by_launcher(); }

std::string game_update_value() { return game_update().words().value; }

std::string game_update_page_text() {
  game_update().page_drawn();
  return game_update().words().text;
}

std::string game_update_news() { return game_update().words().news; }

void game_update_choose() { game_update().choose(); }

} // namespace x2::native

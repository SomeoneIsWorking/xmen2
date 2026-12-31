/* See suspended_game.h. */
#include "suspended_game.h"

#include "event_pump.h"
#include "kept_objects.h"
#include "kept_state.h"
#include "mod_session.hpp"
#include "online_requests.hpp"
#include "own_build.hpp"
#include "suspended_image.h"
#include "user_data.h"
#include "x2_log.h"
#include "x86_engine.h"
#include "x86rt.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>
#include <game_suspend/keeper.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace x2::native {
namespace {

using game_suspend::NotNow;
using game_suspend::Taken;

constexpr const char *kGame = "xmen2";
constexpr const char *kModsFact = "mods";
constexpr std::chrono::milliseconds kLongestLeave{4000};

std::string joined(const std::vector<std::string> &names) {
  std::string all;
  for (const std::string &name : names) {
    all += name + '\n';
  }
  return all;
}

std::vector<std::string> split(const std::string &all) {
  std::vector<std::string> names;
  for (std::size_t at = 0; at < all.size();) {
    const std::size_t end = all.find('\n', at);
    names.push_back(all.substr(at, end - at));
    at = end == std::string::npos ? all.size() : end + 1u;
  }
  return names;
}

std::string unusable(const game_suspend::Header &header) {
  if (std::string why = game_suspend::sameWriter(own_build())(header);
      !why.empty()) {
    return why;
  }
  const auto mods = header.facts.find(kModsFact);
  if (mods != header.facts.end() && !mods::mods_there(split(mods->second))) {
    return "A mod of the suspended game is not there any more.";
  }
  return {};
}

class SuspendedGame {
public:
  void service(const X86pCpu &cpu) {
    if (resumed_) {
      resumed_->done();
      resumed_.reset();
      x2_log_info("suspended game: on again\n");
      answer({});
    }
    if (!watching_) {
      watching_ = SDL_AddEventWatch(heard, this);
    }
    cpu_ = &cpu;
    event_pump_frame();
    keeper_.service();
    cpu_ = nullptr;
  }

  void ask(std::function<void(const std::string &)> told) {
    keeper_.suspend([this, told = std::move(told)](const std::string &refused) {
      suspended_ = refused.empty();
      told(refused);
    });
  }

  void quit() {
    if (!suspended_ && !refused_) {
      keeper_.clear(kGame);
    }
  }

  void resume(bool wanted, std::function<void(const std::string &)> told) {
    wanted_ = wanted;
    told_ = std::move(told);
  }

  /* False when the game starts from the beginning. */
  bool go_on(X86pCpu &cpu) {
    if (!wanted_.value_or(keeper_.automaticStart().has_value())) {
      return false;
    }
    auto found = keeper_.resume(kGame);
    if (const auto *none = std::get_if<game_suspend::Refusal>(&found)) {
      refuse(none->reason);
      return false;
    }
    resumed_ = std::move(std::get<game_suspend::Resume>(found));
    std::optional<SuspendedImage> image;
    try {
      image.emplace(resumed_->reading());
    } catch (const kept::Error &error) {
      resumed_->failed();
      resumed_.reset();
      refuse(error.what());
      return false;
    }
    try {
      image->load(cpu);
    } catch (const kept::Error &error) {
      resumed_->failed();
      refuse(error.what());
      std::exit(1);
    }
    image->go_on(cpu);
    return true;
  }

private:
  /* The player leaves, after which Android may end the process without another
     word, or comes back to it. */
  static bool SDLCALL heard(void *self, SDL_Event *event) {
    auto &game = *static_cast<SuspendedGame *>(self);
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
      game.leave();
    } else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
      game.keeper_.returned();
    }
    return true;
  }

  void leave() {
    const std::uint64_t begun = SDL_GetTicks();
    const game_suspend::Left left = keeper_.leave(kLongestLeave);
    if (left.kept == game_suspend::Left::Kept::Now) {
      x2_log_info("suspended game: kept in %d ms\n",
                  static_cast<int>(SDL_GetTicks() - begun));
    } else {
      x2_log_info("suspended game: not kept: %s\n", left.reason.c_str());
    }
  }

  Taken take() {
    if (cpu_ == nullptr) {
      return NotNow{"The game is loading."};
    }
    if (std::string why = suspended_game_refusal(); !why.empty()) {
      return NotNow{std::move(why)};
    }
    try {
      kept::PutAway::all(*cpu_);
      return game_suspend::State{
          .game = kGame,
          .writer = own_build(),
          .facts = {{kModsFact, joined(mods::mods_names_in_play())}},
          .parts = suspended_image_take(*cpu_)};
    } catch (const kept::Error &error) {
      return NotNow{error.what()};
    }
  }

  void refuse(const std::string &why) {
    refused_ = true;
    x2_log_error("suspended game: %s\n", why.c_str());
    answer(why);
  }

  void answer(const std::string &refused) {
    if (auto told = std::exchange(told_, {})) {
      told(refused);
    }
  }

  game_suspend::Keeper keeper_{
      {std::filesystem::path(user_data_folder()) / "suspended", unusable},
      [this](auto) { return take(); }};
  const X86pCpu *cpu_ = nullptr;
  bool watching_ = false;
  std::optional<bool> wanted_;
  std::function<void(const std::string &)> told_;
  std::optional<game_suspend::Resume> resumed_;
  std::atomic<bool> suspended_{false};
  /* One is there that could not be gone on with this time. */
  bool refused_ = false;
};

SuspendedGame &suspended_game() {
  static SuspendedGame one;
  return one;
}

} // namespace

std::string suspended_game_refusal() {
  if (lan::online_requests().in_session()) {
    return "Not during an online game.";
  }
  switch (lan::online_requests().online().state) {
  case net::OnlineView::State::Waiting:
  case net::OnlineView::State::Connecting:
  case net::OnlineView::State::Playing:
    return "Not during an online game.";
  case net::OnlineView::State::Idle:
  case net::OnlineView::State::Ended:
    break;
  }
  return guest_threads_beside_main() ? "Not during a movie." : "";
}

void suspended_game_ask(std::function<void(const std::string &)> told) {
  suspended_game().ask(std::move(told));
}

void suspended_game_close() {
  SDL_Event quit{};
  quit.type = SDL_EVENT_QUIT;
  quit.quit.timestamp = SDL_GetTicksNS();
  SDL_PushEvent(&quit);
}

void suspended_game_service(const X86pCpu &cpu) {
  suspended_game().service(cpu);
}

void suspended_game_quit(std::uint32_t code) {
  if (code == 0u) {
    suspended_game().quit();
  }
}

void suspended_game_resume(bool wanted,
                           std::function<void(const std::string &)> told) {
  suspended_game().resume(wanted, std::move(told));
}

void game_run(X86pCpu &cpu, uint32_t entry) {
  if (suspended_game().go_on(cpu)) {
    return;
  }
  /* Not a call that returns: the game leaves through exit(). */
  engine_program_entry(entry);
  x86_dispatch(&cpu, entry);
}

} // namespace x2::native

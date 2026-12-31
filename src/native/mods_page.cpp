#include "mods_page.hpp"

#include "gpu_device.h"
#include "mod_library.hpp"
#include "mod_session.hpp"
#include "port_option_catalog.hpp"
#include "win_path.h"
#include "x2_log.h"

#include "setup_ui/system_dialog.h"

#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace x2::native {
namespace {

using x2::mods::Mod;
using x2::mods::ModLibrary;

constexpr const char *kAbout =
    "Mods for the 2005 PC game add a hero or costumes, or change how the game "
    "looks. The installed game stays as it is.\n"
    "In an online game, everybody plays with the mods of the host.";
/* This many pictures after a level's scene was opened, the level runs. */
constexpr unsigned long kLevelRuns = 300u;

/* The file behind an address of Android's, copied to where it can be read. A
   name that starts with a dot tells the library that it is not the mod's. */
bool fetch(const std::string &address, const std::filesystem::path &to) {
  SDL_IOStream *in = SDL_IOFromFile(address.c_str(), "rb");
  if (in == nullptr) {
    x2_log_error("MODS: %s\n", SDL_GetError());
    return false;
  }
  std::error_code failed;
  std::filesystem::create_directories(to.parent_path(), failed);
  std::ofstream out(to, std::ios::binary | std::ios::trunc);
  std::vector<char> chunk(1u << 16u);
  while (const std::size_t got = SDL_ReadIO(in, chunk.data(), chunk.size())) {
    out.write(chunk.data(), static_cast<std::streamsize>(got));
  }
  const bool whole = SDL_GetIOStatus(in) == SDL_IO_STATUS_EOF;
  SDL_CloseIO(in);
  out.close();
  return whole && out;
}

class ModsPage {
public:
  ModsPage() : library_(x2::mods::mods_folder()) {}
  ~ModsPage() {
    if (worker_.joinable()) {
      worker_.join();
    }
  }
  ModsPage(const ModsPage &) = delete;
  ModsPage &operator=(const ModsPage &) = delete;

  std::optional<ModRow> row(std::size_t index) {
    const std::lock_guard<std::mutex> hold(lock_);
    const std::vector<Mod> &mods = listed();
    return index < mods.size()
               ? std::optional(
                     ModRow{mods[index].name, mods[index].from, mods[index].on})
               : std::nullopt;
  }

  std::string text() {
    const std::lock_guard<std::mutex> hold(lock_);
    if (!news_.empty()) {
      return news_;
    }
    const std::string trouble = x2::mods::mods_trouble();
    return trouble.empty() ? kAbout : trouble;
  }

  void ask(bool folder, SDL_Window *window) {
    if (busy_ || dialog_ != nullptr) {
      return;
    }
    if (mods_page_row(kModRows - 1u)) {
      say("There is room for " + std::to_string(kModRows) +
          " mods. Remove one first.");
      return;
    }
    setup_ui::DialogRequest request;
    request.window = window;
    if (folder) {
      request.kind = setup_ui::DialogRequest::Kind::Folder;
    } else {
#if defined(__ANDROID__)
      request.filters = {{"All files", "*"}};
#else
      request.filters = {{"Mods (ZIP, 7z)", "zip;7z"}, {"All files", "*"}};
#endif
    }
    dialog_ = std::make_unique<setup_ui::SystemDialog>(request);
  }

  void step(std::size_t index) {
    const auto mod = row(index);
    if (busy_ || !mod) {
      return;
    }
    const bool done = library_.set_on(mod->name, !mod->on);
    changed(done ? "" : "The folder for mods cannot be written.");
  }

  void remove_off() {
    if (busy_) {
      return;
    }
    unsigned count = 0;
    for (const Mod &mod : library_.list()) {
      if (!mod.on && library_.remove(mod.name)) {
        ++count;
      }
    }
    changed(count == 0u   ? "Every mod is on. Turn one off to remove it."
            : count == 1u ? "One mod is removed."
                          : std::to_string(count) + " mods are removed.");
  }

  void refresh() {
    const std::lock_guard<std::mutex> hold(lock_);
    mods_.reset();
  }

  void answered(std::filesystem::path source) {
    const std::lock_guard<std::mutex> hold(lock_);
    answer_ = std::move(source);
  }

  void service() {
    let_it_start();
    if (dialog_ != nullptr) {
      const auto answer = dialog_->answer();
      using State = setup_ui::SystemDialog::State;
      if (answer.state == State::Open) {
        return;
      }
      dialog_.reset();
      if (answer.state == State::Chosen && !answer.paths.empty()) {
        answered(answer.paths.front());
      } else if (answer.state == State::Failed) {
        x2_log_error("MODS: no file window: %s\n", answer.error.c_str());
        say("This system shows no window to choose a file. Put the mod's ZIP "
            "or 7z file into this folder and start the game again:\n" +
            x2::mods::mods_folder());
      }
    }
    if (!busy_) {
      if (const auto chosen = take_answer()) {
        add(*chosen);
      }
    }
    if (busy_ && done_) {
      worker_.join();
      busy_ = false;
      changed(added_ ? *added_ +
                           " is added. It is in the next game that is started "
                           "or loaded."
                     : "This mod was not added. " + why_);
    }
  }

private:
  /* A level that runs, or the main menu (main_menu_row.cpp). */
  static void let_it_start() {
    static unsigned long opened_at = 0;
    if (opened_at == 0u && *k32_last_map_opened() != '\0') {
      opened_at = gpu_frames_presented() + 1u;
    }
    if (opened_at != 0u && gpu_frames_presented() > opened_at + kLevelRuns) {
      x2::mods::mods_let_it_start();
    }
  }

  void add(const std::filesystem::path &source) {
    say("Adding the mod...");
    busy_ = true;
    done_ = false;
    worker_ = std::thread([this, source] {
      why_.clear();
      const std::string address = source.string();
      if (address.starts_with("content:")) {
        const auto copy = library_.root() / ".picked";
        if (fetch(address, copy)) {
          added_ = library_.add(copy, why_);
        } else {
          added_.reset();
          why_ = "The file could not be read.";
        }
        std::error_code failed;
        std::filesystem::remove(copy, failed);
      } else {
        added_ = library_.add(source, why_);
      }
      done_ = true;
    });
  }

  std::optional<std::filesystem::path> take_answer() {
    const std::lock_guard<std::mutex> hold(lock_);
    return std::exchange(answer_, std::nullopt);
  }

  void say(std::string text) {
    const std::lock_guard<std::mutex> hold(lock_);
    news_ = std::move(text);
  }
  void changed(std::string text) {
    const std::lock_guard<std::mutex> hold(lock_);
    news_ = std::move(text);
    mods_.reset();
    x2::mods::mods_changed();
  }
  /* With the lock held. */
  const std::vector<Mod> &listed() {
    if (!mods_) {
      mods_ = library_.list();
    }
    return *mods_;
  }

  ModLibrary library_;
  std::mutex lock_;
  std::optional<std::vector<Mod>> mods_;
  std::string news_;
  std::optional<std::filesystem::path> answer_;
  std::unique_ptr<setup_ui::SystemDialog> dialog_;
  std::thread worker_;
  bool busy_ = false;
  std::atomic<bool> done_{false};
  /* The worker's, until it is done. */
  std::optional<std::string> added_;
  std::string why_;
};

ModsPage &page() {
  static ModsPage one;
  return one;
}

} // namespace

bool mods_offered() { return true; }

std::optional<ModRow> mods_page_row(std::size_t index) {
  return page().row(index);
}

std::string mods_page_text() { return page().text(); }

void mods_page_choose(std::string_view key, SDL_Window *window) {
  if (key == "mods_remove") {
    page().remove_off();
  } else {
    page().ask(key == "mods_add_folder", window);
  }
}

void mods_page_step(std::size_t index) { page().step(index); }

void mods_page_add(const std::string &path) { page().answered(path); }

void mods_page_refresh() { page().refresh(); }

void mods_page_service() { page().service(); }

} // namespace x2::native

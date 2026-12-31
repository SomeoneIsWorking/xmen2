#include "mods_page.hpp"

#include "gpu_device.h"
#include "mod_library.hpp"
#include "mod_manifest.hpp"
#include "mod_session.hpp"
#include "win_path.h"
#include "x2_log.h"

#include "setup_ui/system_dialog.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace x2::native {
namespace {

using x2::mods::Archive;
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
                     ModRow{x2::mods::mod_folder_name(mods[index].name),
                            mods[index].from, mods[index].on})
               : std::nullopt;
  }

  std::size_t count() {
    const std::lock_guard<std::mutex> hold(lock_);
    return listed().size();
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
    if (count() >= x2::mods::kMostSharedMods) {
      say("There is room for " + std::to_string(x2::mods::kMostSharedMods) +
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
    const auto mod = [&]() -> std::optional<Mod> {
      const std::lock_guard<std::mutex> hold(lock_);
      const std::vector<Mod> &mods = listed();
      return index < mods.size() ? std::optional(mods[index]) : std::nullopt;
    }();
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
    ++changes_;
  }

  std::vector<ModInFolder> in_folder() {
    /* The session takes in what lay there at the start. */
    x2::mods::mods_in_play();
    std::vector<Archive> now = library_.archives();
    bool gone = false;
    {
      const std::lock_guard<std::mutex> hold(lock_);
      for (const Archive &had : seen_) {
        if (std::ranges::find(now, had.file, &Archive::file) == now.end()) {
          /* The game may still open its files, so the folder goes at the next
             start. */
          library_.remove(library_.name_of(had));
          refused_.erase(had.file);
          gone = true;
        }
      }
      for (const Archive &one : now) {
        const auto had = std::ranges::find(seen_, one.file, &Archive::file);
        if (had == seen_.end() ? !library_.unpacked(one) || looked_
                               : *had != one) {
          refused_.erase(one.file);
          std::erase_if(waiting_, [&](const Archive &other) {
            return other.file == one.file;
          });
          waiting_.push_back(one);
        }
      }
      looked_ = true;
      seen_ = std::move(now);
    }
    if (gone) {
      changed("");
    }
    const std::lock_guard<std::mutex> hold(lock_);
    mods_.reset();
    std::vector<ModInFolder> all;
    for (const Mod &mod : listed()) {
      all.push_back({mod.archive.empty() ? mod.name : mod.archive, mod.on, {}});
    }
    const auto listed_as = [&](const std::string &file) {
      return std::ranges::find(all, file, &ModInFolder::id);
    };
    for (const Archive &one : waiting_) {
      if (listed_as(one.file) == all.end()) {
        all.push_back({one.file, true, {}});
      }
    }
    for (const auto &[file, why] : refused_) {
      if (const auto at = listed_as(file); at != all.end()) {
        at->problem = why;
      } else {
        all.push_back({file, false, why});
      }
    }
    return all;
  }

  bool turn(const std::string &id, bool on) {
    const auto mods = library_.list();
    const auto mod = std::ranges::find_if(mods, [&](const Mod &one) {
      return (one.archive.empty() ? one.name : one.archive) == id;
    });
    if (mod == mods.end()) {
      return false;
    }
    if (mod->on != on) {
      changed(library_.set_on(mod->name, on)
                  ? ""
                  : "The folder for mods cannot be written.");
    }
    return true;
  }

  unsigned changes() const { return changes_; }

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
      } else if (const auto archive = next_waiting()) {
        unpack(*archive);
      }
    }
    if (busy_ && done_) {
      worker_.join();
      busy_ = false;
      unpacked();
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
    work([this, source] {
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
    });
  }

  void unpack(const Archive &archive) {
    unpacking_ = archive.file;
    work([this, archive] { added_ = library_.unpack(archive, why_); });
  }

  void work(std::function<void()> job) {
    say("Adding the mod...");
    busy_ = true;
    done_ = false;
    worker_ = std::thread([this, job = std::move(job)] {
      why_.clear();
      job();
      done_ = true;
    });
  }

  /* It waits until it is unpacked, so that openSU is not told it is gone. */
  std::optional<Archive> next_waiting() {
    const std::lock_guard<std::mutex> hold(lock_);
    return waiting_.empty() ? std::nullopt : std::optional(waiting_.front());
  }

  void unpacked() {
    const std::lock_guard<std::mutex> hold(lock_);
    if (unpacking_.empty()) {
      return;
    }
    std::erase_if(waiting_, [this](const Archive &one) {
      return one.file == unpacking_;
    });
    if (!added_) {
      refused_[unpacking_] = why_;
    }
    unpacking_.clear();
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
    ++changes_;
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
  /* The archives in the folder when openSU last asked, those still to be
     unpacked, and why one could not be. */
  bool looked_ = false;
  std::vector<Archive> seen_;
  std::vector<Archive> waiting_;
  std::map<std::string, std::string> refused_;
  std::atomic<unsigned> changes_{0u};
  std::optional<std::filesystem::path> answer_;
  std::unique_ptr<setup_ui::SystemDialog> dialog_;
  std::thread worker_;
  bool busy_ = false;
  /* The file name of the archive the worker unpacks, if it does. */
  std::string unpacking_;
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

std::size_t mods_page_count() { return page().count(); }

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

std::vector<ModInFolder> mods_in_folder() { return page().in_folder(); }

bool mods_turn(const std::string &id, bool on) { return page().turn(id, on); }

unsigned mods_page_changes() { return page().changes(); }

void mods_page_service() { page().service(); }

} // namespace x2::native

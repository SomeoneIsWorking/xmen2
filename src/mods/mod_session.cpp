#include "mod_session.hpp"

#include "kept_state.h"
#include "mod_library.hpp"
#include "user_data.h"
#include "x2_log.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <system_error>

namespace x2::mods {
namespace {

constexpr std::string_view kPortraits = "ui/models/characters/";
/* The starts in a row that did not come as far as the menu. */
constexpr const char *kStarts = ".starts";
constexpr int kMostFailedStarts = 2;

class Session {
public:
  Session() : library_(std::filesystem::path(mods_folder())) {
    library_.prepare();
    const auto mods = library_.list();
    if (std::ranges::none_of(mods, &Mod::on)) {
      return;
    }
    const std::filesystem::path path = library_.root() / kStarts;
    int starts = 0;
    std::ifstream(path) >> starts;
    if (starts >= kMostFailedStarts) {
      trouble_ = "The game did not start twice in a row, so it plays without "
                 "mods now. Turn off the mod that was added last.";
      x2_log_error("MODS: %d starts did not finish; this one has no mods.\n",
                   starts);
      return;
    }
    std::ofstream(path) << starts + 1;
    in_play_.push_back(std::make_unique<LoadedMods>(library_.load()));
  }

  /* Stays where it is for the whole run: the game may still be opening a file
     by a name in it. */
  const LoadedMods &loaded() {
    const std::lock_guard<std::mutex> hold(lock_);
    return *in_play_.back();
  }

  void change() { changed_ = true; }
  bool changed() const { return changed_; }
  void play(std::optional<std::vector<std::string>> names) {
    const std::lock_guard<std::mutex> hold(lock_);
    chosen_ = std::move(names);
    changed_ = true;
  }
  /* True when the list of heroes is another one now, which it is only made with
     `heroes_too`. */
  bool refresh(bool heroes_too) {
    if (!changed_) {
      return false;
    }
    const auto chosen = [this] {
      const std::lock_guard<std::mutex> hold(lock_);
      return chosen_;
    }();
    auto now = std::make_unique<LoadedMods>(chosen ? library_.load(*chosen)
                                                   : library_.load());
    const bool other_heroes = !same_heroes(*now, loaded());
    if (other_heroes && !heroes_too) {
      return false;
    }
    changed_ = false;
    const std::lock_guard<std::mutex> hold(lock_);
    if (other_heroes) {
      trouble_.clear();
      ids_.clear();
      added_ = 0;
      more_.clear();
    }
    in_play_.push_back(std::move(now));
    ++number_;
    return other_heroes;
  }
  unsigned number() const { return number_; }

  void started() {
    std::error_code failed;
    std::filesystem::remove(library_.root() / kStarts, failed);
  }

  void heroes_placed(const HeroesPlaced &placed,
                     const std::vector<std::string> &lacking) {
    const std::lock_guard<std::mutex> hold(lock_);
    ids_.clear();
    added_ = placed.added ? static_cast<int>(*placed.added) + 1 : 0;
    for (const std::size_t at : placed.at) {
      ids_.insert(static_cast<int>(at) + 1);
    }
    more_ = placed.more;
    if (!lacking.empty()) {
      trouble_ = "Not in the game, as a file is missing from the mod: " +
                 lacking.front();
      if (lacking.size() > 1u) {
        trouble_ += " and " + std::to_string(lacking.size() - 1u) + " more";
      }
      trouble_ += ".";
    } else if (!placed.left_out.empty()) {
      trouble_ = placed.left_out.front() +
                 " is not in the game: it has room for " +
                 std::to_string(1u + kMostMoreHeroes) +
                 " added heroes. Turn another hero's mod off.";
    }
  }
  std::vector<Node> more() {
    const std::lock_guard<std::mutex> hold(lock_);
    return more_;
  }
  bool unlocked(int id) {
    const std::lock_guard<std::mutex> hold(lock_);
    return ids_.contains(id);
  }
  int added() {
    const std::lock_guard<std::mutex> hold(lock_);
    return added_;
  }
  std::string trouble() {
    const std::lock_guard<std::mutex> hold(lock_);
    return trouble_;
  }

  bool there(const std::vector<std::string> &names) const {
    const auto mods = library_.list();
    return std::ranges::all_of(names, [&mods](const std::string &name) {
      return std::ranges::find(mods, name, &Mod::name) != mods.end();
    });
  }
  /* For a suspended game, which goes on with the same mods only. */
  void state(kept::Stream &stream) {
    const std::lock_guard<std::mutex> hold(lock_);
    std::vector<std::string> names = in_play_.back()->names;
    auto count = static_cast<std::uint32_t>(names.size());
    stream.count(count);
    names.resize(count);
    for (std::string &name : names) {
      stream.text(name);
    }
    if (stream.loading()) {
      in_play_.push_back(std::make_unique<LoadedMods>(library_.load(names)));
    }
    bool changed = changed_;
    unsigned number = number_;
    std::vector<int> ids(ids_.begin(), ids_.end());
    auto more = native::xmlb::serialise({"more", {}, more_});
    stream.value(changed);
    stream.value(number);
    stream.value(added_);
    stream.list(ids);
    stream.list(more);
    stream.text(trouble_);
    if (stream.loading()) {
      const auto list = native::xmlb::parse(more);
      if (!list) {
        throw kept::Error("The suspended game's file is damaged.");
      }
      /* Another choice since then counts from the next game, as always. */
      std::vector<std::string> on;
      for (const Mod &mod : library_.list()) {
        if (mod.on) {
          on.push_back(mod.name);
        }
      }
      changed_ = changed || on != names;
      number_ = number;
      ids_ = {ids.begin(), ids.end()};
      more_ = list->children;
    }
  }

private:
  static bool same_heroes(const LoadedMods &a, const LoadedMods &b) {
    const auto list_of = [](const LoadedMods &mods) {
      const auto at = mods.files.find("data/herostat.engb");
      return at == mods.files.end() ? std::string() : at->second;
    };
    return list_of(a) == list_of(b) &&
           std::ranges::equal(a.heroes, b.heroes, {}, native::xmlb::serialise,
                              native::xmlb::serialise);
  }

  ModLibrary library_;
  std::mutex lock_;
  /* What was in play before and, last, what is. */
  std::vector<std::unique_ptr<LoadedMods>> in_play_ = first();
  std::atomic<bool> changed_{false};
  /* A friend's mods, in place of the ones that are on. */
  std::optional<std::vector<std::string>> chosen_;
  std::atomic<unsigned> number_{0u};
  std::set<int> ids_;
  int added_ = 0;
  std::vector<Node> more_;
  std::string trouble_;

  static std::vector<std::unique_ptr<LoadedMods>> first() {
    std::vector<std::unique_ptr<LoadedMods>> none;
    none.push_back(std::make_unique<LoadedMods>());
    return none;
  }
};

Session &session() {
  static Session one;
  return one;
}

void session_state(kept::Stream &stream) { session().state(stream); }
X2_KEEP_BY(session_state);

const char *file_at(const std::string &place) {
  const auto &files = session().loaded().files;
  const auto at = files.find(place);
  return at == files.end() ? nullptr : at->second.c_str();
}

/* "data/talents/cable.frgb": a file the game has in each language. */
bool of_a_language(std::string_view place) {
  return place.size() > 5u && place[place.size() - 5u] == '.' &&
         place.ends_with("gb") && !place.ends_with(".pkgb");
}

} // namespace

std::string mods_folder() { return native::user_data_folder() + "/mods"; }

const char *mod_file(const std::string &place,
                     const std::function<bool()> &in_install) {
  if (session().loaded().files.empty()) {
    return nullptr;
  }
  const char *file = file_at(place);
  if (file != nullptr || !of_a_language(place)) {
    return file;
  }
  const std::string stem = place.substr(0, place.size() - 4u);
  file = file_at(stem + "engb");
  if (file == nullptr) {
    file = file_at(stem + "xmlb");
  }
  return file != nullptr && !in_install() ? file : nullptr;
}

void mods_changed() { session().change(); }
void mods_play(std::optional<std::vector<std::string>> names) {
  session().play(std::move(names));
}
std::vector<std::string> mods_names_in_play() {
  return session().loaded().names;
}
bool mods_there(const std::vector<std::string> &names) {
  return session().there(names);
}
bool mods_wait() { return session().changed(); }
bool mods_game_begins() { return session().refresh(true); }
void mods_level_loads() { session().refresh(false); }
unsigned mods_in_play() { return session().number(); }

bool mods_add_heroes() {
  return !session().loaded().heroes.empty() ||
         mod_file("data/herostat.engb", [] { return false; }) != nullptr;
}

std::optional<Node> with_mod_heroes(const Node &retail, const FileThere &there,
                                    std::string *why) {
  Node list = retail;
  if (list.children.empty()) {
    *why = "it lists no heroes";
    return std::nullopt;
  }
  const HeroesWithFiles added = heroes_with_files(
      session().loaded().heroes, [&there](const std::string &place) {
        return file_at(place) != nullptr || there(place);
      });
  for (const std::string &one : added.lacking) {
    x2_log_error("MODS: a hero is left out for want of a file: %s\n",
                 one.c_str());
  }
  session().heroes_placed(place_heroes(list, added.heroes), added.lacking);
  return list;
}

std::optional<Node> with_more_heroes(const Node &retail, std::string *) {
  Node list = retail;
  list.children = session().more();
  return list;
}

std::optional<Node> with_mod_portraits(const Node &retail, std::string *) {
  Node package = retail;
  std::set<std::string> added;
  for (const auto &[place, file] : session().loaded().files) {
    if (place.starts_with(kPortraits) && place.ends_with(".igb")) {
      added.insert(place.substr(0, place.size() - 4u));
    }
  }
  for (const std::string &model : added) {
    if (std::ranges::none_of(package.children, [&](const Node &had) {
          return had.get("filename") == model;
        })) {
      package.children.push_back({"model", {{"filename", model}}, {}});
    }
  }
  return package;
}

bool mod_hero_unlocked(int id) { return session().unlocked(id); }
int mod_hero_added() { return session().added(); }
std::size_t mods_more_heroes() { return session().more().size(); }

namespace {
std::atomic<bool> g_more_read{false};
}
void mods_read_more_heroes(bool now) { g_more_read = now; }
bool mods_more_heroes_read() { return g_more_read; }

std::string mods_trouble() { return session().trouble(); }

void mods_let_it_start() {
  static std::atomic<bool> told{false};
  if (!told.exchange(true)) {
    session().started();
  }
}

} // namespace x2::mods

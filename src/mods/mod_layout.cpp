#include "mod_layout.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <map>
#include <set>

namespace x2::mods {
namespace {

/* The folders the game reads, in small letters. */
constexpr std::array<std::string_view, 18> kGameFolders{
    "actors",    "automaps", "conversations", "data",   "dialogs",
    "effects",   "hud",      "maps",          "models", "motionpaths",
    "movies",    "packages", "scripts",       "skybox", "sounds",
    "subtitles", "texs",     "textures",
};

bool game_folder(std::string_view name) {
  return name == "ui" ||
         std::ranges::find(kGameFolders, name) != kGameFolders.end();
}

std::vector<std::string_view> parts_of(std::string_view path) {
  std::vector<std::string_view> parts;
  while (!path.empty()) {
    const std::size_t end = std::min(path.find('/'), path.size());
    parts.push_back(path.substr(0, end));
    path.remove_prefix(std::min(end + 1u, path.size()));
  }
  return parts;
}

constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

/* How many folders lie over the game folder `parts` goes through. */
std::size_t depth_of(const std::vector<std::string_view> &parts) {
  for (std::size_t i = 0; i + 1u < parts.size(); ++i) {
    if (game_folder(small_letters(parts[i]))) {
      return i;
    }
  }
  return kNone;
}

using Names = std::vector<std::string>;

/* The mods in `names`, whose first `over` folders are the same: the one whose
   game folders lie right here, and those in the folders beside them that add
   other heroes. All of `names` when it is a single mod. */
std::vector<Names> mods_in(const Names &names, std::size_t over,
                           const HeroesIn &heroes_in) {
  Names here;
  bool plays_here = false;
  std::map<std::string, Names> folders;
  for (const std::string &name : names) {
    const std::string path = safe_relative(name);
    const auto parts = parts_of(path);
    const std::size_t depth = depth_of(parts);
    plays_here = plays_here || depth == over;
    if (depth == over || parts.size() <= over + 1u) {
      here.push_back(name);
    } else {
      folders[small_letters(parts[over])].push_back(name);
    }
  }
  /* A folder with no game folder in it is a text's or a picture's. */
  for (auto at = folders.begin(); at != folders.end();) {
    const bool none =
        std::ranges::all_of(at->second, [](const std::string &name) {
          const std::string path = safe_relative(name);
          return depth_of(parts_of(path)) == kNone;
        });
    if (none) {
      std::ranges::copy(at->second, std::back_inserter(here));
    }
    at = none ? folders.erase(at) : std::next(at);
  }
  std::vector<Names> found;
  std::set<std::string> heroes;
  std::size_t with_heroes = 0;
  if (plays_here) {
    const Names own = heroes_in(here);
    heroes.insert(own.begin(), own.end());
    with_heroes = own.empty() ? 0u : 1u;
    found.push_back(std::move(here));
  }
  for (const auto &[folder, files] : folders) {
    const Names own = heroes_in(files);
    const std::size_t before = heroes.size();
    heroes.insert(own.begin(), own.end());
    if (heroes.size() != before) {
      ++with_heroes;
    } else if (!own.empty() || plays_here) {
      continue; /* Another version or an extra of one that is in. */
    }
    std::ranges::move(mods_in(files, over + 1u, heroes_in),
                      std::back_inserter(found));
  }
  /* A single folder may hold several. */
  const bool several =
      with_heroes > 1u || (!plays_here && folders.size() == 1u);
  return several && found.size() > 1u ? found : std::vector<Names>{names};
}

} // namespace

std::string small_letters(std::string_view text) {
  std::string out(text);
  std::ranges::transform(out, out.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return out;
}

std::string safe_relative(std::string_view name) {
  std::string path(name);
  std::ranges::replace(path, '\\', '/');
  if (path.empty() || path.front() == '/' ||
      path.find(':') != std::string::npos ||
      path.find('\0') != std::string::npos) {
    return {};
  }
  std::string out;
  for (const std::string_view part : parts_of(path)) {
    if (part == "..") {
      return {};
    }
    if (part.empty() || part == ".") {
      continue;
    }
    out += out.empty() ? "" : "/";
    out += part;
  }
  return out;
}

ModLayout lay_out_mod(const std::vector<std::string> &names) {
  ModLayout layout;
  std::vector<std::string> safe;
  std::size_t top = kNone;
  for (const std::string &name : names) {
    const std::string path = safe_relative(name);
    if (path.empty()) {
      layout.refused = "It holds a file that leads out of its folder.";
      return layout;
    }
    const auto parts = parts_of(path);
    if (small_letters(parts.back()) == "xmen2.exe") {
      layout.refused = "It changes the game's program, XMen2.exe. Only mods "
                       "that change the game's files work here.";
      return layout;
    }
    top = std::min(top, depth_of(parts));
  }
  if (top == kNone) {
    layout.refused = "None of the game's folders is in it, such as Actors, "
                     "Data or UI.";
    return layout;
  }
  std::map<std::string, std::string> placed;
  for (const std::string &name : names) {
    const std::string path = safe_relative(name);
    const auto parts = parts_of(path);
    if (small_letters(path).ends_with(".txt")) {
      layout.texts.push_back(name);
    }
    if (depth_of(parts) != top) {
      continue;
    }
    std::string place;
    for (std::size_t i = top; i < parts.size(); ++i) {
      place += place.empty() ? "" : "/";
      place += small_letters(parts[i]);
    }
    if (const auto [at, added] = placed.emplace(place, name); !added) {
      layout.refused = "It holds several versions of the same files. Unpack "
                       "it, then add the folder of one version.";
      layout.files.clear();
      return layout;
    }
    layout.files.push_back({name, std::move(place)});
  }
  std::ranges::stable_sort(layout.texts, {}, [](const std::string &name) {
    return std::ranges::count_if(name,
                                 [](char c) { return c == '/' || c == '\\'; });
  });
  return layout;
}

ModLayout lay_out_mods(const std::vector<std::string> &names,
                       const HeroesIn &heroes_in) {
  const auto mods = mods_in(names, 0u, heroes_in);
  if (mods.size() == 1u) {
    return lay_out_mod(names);
  }
  ModLayout all;
  std::map<std::string, std::size_t> placed;
  for (const Names &mod : mods) {
    ModLayout one = lay_out_mod(mod);
    if (!one.refused.empty()) {
      all = {};
      all.refused = "In \"" + mod.front() + "\": " + one.refused;
      return all;
    }
    for (PlacedFile &file : one.files) {
      /* As between two mods of the library, the later one's counts. */
      const auto [at, added] = placed.emplace(file.place, all.files.size());
      if (added) {
        all.files.push_back(std::move(file));
      } else {
        all.files[at->second] = std::move(file);
        ++all.replaced;
      }
    }
    std::ranges::move(one.texts, std::back_inserter(all.texts));
  }
  return all;
}

} // namespace x2::mods

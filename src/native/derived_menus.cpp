#include "derived_menus.hpp"

#include "friend_code_rows.hpp"
#include "guest_path.h"
#include "host_files.h"
#include "main_menu_row.hpp"
#include "mod_layout.hpp"
#include "mod_session.hpp"
#include "options_menu_derived.hpp"
#include "shell32.h"
#include "win_path.h"
#include "x2_log.h"

#include <array>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace x2::native {
namespace {

/* A menu file, a package its menu loads, or a list the mods add to. */
struct DerivedMenu {
  std::string_view stem;
  std::string_view title;
  std::optional<xmlb::Node> (*derive)(const xmlb::Node &retail,
                                      std::string *why);
  /* Only then, or always. */
  bool (*wanted)() = nullptr;
};

bool in_install(const std::string &place) {
  struct stat found;
  return host_stat(win_path(place.c_str()), &found) == 0;
}

std::optional<xmlb::Node> derive_heroes(const xmlb::Node &retail,
                                        std::string *why) {
  return mods::with_mod_heroes(retail, in_install, why);
}

constexpr std::string_view kDerivedDir = "derived";
constexpr std::array<DerivedMenu, 7> kMenus{{
    {"ui/menus/main.", "the main menu", derive_main_menu},
    {"ui/menus/campaign_lobby.", "the online lobby", derive_lobby_menu},
    {"ui/menus/options.", "Options", derive_options_menu},
    {"packages/generated/maps/package/menus/options.", "the art of Options",
     derive_options_package},
    {"data/herostat.", "the list of heroes", derive_heroes,
     mods::mods_add_heroes},
    {"packages/generated/maps/package/menus/characters_heads.", "the portraits",
     mods::with_mod_portraits, mods::mods_add_heroes},
    {"packages/generated/maps/package/menus/characters_heads_pc.",
     "the portraits", mods::with_mod_portraits, mods::mods_add_heroes},
}};

/* The heroes behind the game's own, whom it reads as one more list. */
constexpr DerivedMenu kMoreHeroes{"data/herostat.", "the list of more heroes",
                                  mods::with_more_heroes};
constexpr std::string_view kMoreHeroesDir = "more/";

/* `guest_path` as "ui/menus/options.engb" from any spelling of it; empty when
   it is not in the install. */
std::string normalised(const char *guest_path) {
  const GuestPath path = guest_path_of(guest_path);
  return path.root == GuestRoot::Install ? mods::small_letters(path.relative)
                                         : std::string();
}

/* The menu `path` names and its entry; nothing for other files. */
std::optional<std::pair<std::string, const DerivedMenu *>>
menu_of(const std::string &path) {
  for (const DerivedMenu &menu : kMenus) {
    if (path.size() != menu.stem.size() + 4u ||
        path.compare(0, menu.stem.size(), menu.stem) != 0) {
      continue;
    }
    const std::string_view ext =
        std::string_view(path).substr(menu.stem.size());
    /* xmlb, a language's own (engb, frgb, gegb, ...), or a package's
       pkgb. */
    if (ext == "xmlb" || (ext.size() == 4 && ext.ends_with("gb"))) {
      if (menu.wanted != nullptr && !menu.wanted()) {
        return std::nullopt;
      }
      return std::pair{path, &menu};
    }
  }
  return std::nullopt;
}

bool read_file(const char *path, std::vector<std::uint8_t> *out) {
  FILE *file = host_fopen(path, "rb");
  if (file == nullptr) {
    return false;
  }
  std::uint8_t chunk[16384];
  std::size_t got = 0;
  while ((got = std::fread(chunk, 1, sizeof chunk, file)) > 0) {
    out->insert(out->end(), chunk, chunk + got);
  }
  const bool ok = std::ferror(file) == 0;
  std::fclose(file);
  return ok;
}

const char *modded_file(const std::string &name) {
  return mods::mod_file(name, [&name] { return in_install(name); });
}

/* What the game would open without the port's rows: a mod's file, or the
   install's. */
const char *file_without_rows(const std::string &name) {
  const char *modded = modded_file(name);
  return modded != nullptr ? modded : win_path(name.c_str());
}

bool make_dirs(const std::string &path) {
  for (std::size_t at = 1; at <= path.size(); ++at) {
    if (at == path.size() || path[at] == '/') {
      const std::string part = path.substr(0, at);
      if (host_mkdir(part.c_str(), 0755) != 0 && errno != EEXIST) {
        return false;
      }
    }
  }
  return true;
}

bool write_file(const std::string &path,
                const std::vector<std::uint8_t> &data) {
  /* Not ".new": on Android the install folder's host_replace renames the
     written file to "<name>.new" itself while it swaps (android-release.md),
     so a source already named that is a rename onto itself and fails with
     EIO -- Options then opened without the port's rows. settings.cpp uses
     ".part" for the same reason. */
  const std::string pending = path + ".part";
  FILE *file = host_fopen(pending.c_str(), "wb");
  if (file == nullptr) {
    return false;
  }
  const bool written =
      std::fwrite(data.data(), 1, data.size(), file) == data.size();
  const bool closed = std::fclose(file) == 0;
  return written && closed && host_replace(pending.c_str(), path.c_str()) == 0;
}

/* The derived file for `name`, written on first use under `dir`; empty when it
   cannot be made, and then the install's own file is opened. */
std::string derived_path(const std::string &name, const DerivedMenu &menu,
                         std::string_view dir = {}) {
  const char *saves = save_dir();
  const char *retail = file_without_rows(name);
  std::vector<std::uint8_t> bytes;
  std::string why;
  const std::string title(menu.title);
  if (saves == nullptr || saves[0] == '\0' || retail == nullptr ||
      !read_file(retail, &bytes)) {
    x2_log_error("DERIVED MENU: cannot read \"%s\" to make %s from; "
                 "it opens as the install has it.\n",
                 name.c_str(), title.c_str());
    return {};
  }
  const auto tree = xmlb::parse(bytes);
  const auto derived =
      tree ? menu.derive(*tree, &why) : std::optional<xmlb::Node>();
  if (!derived) {
    x2_log_error("DERIVED MENU: \"%s\" is not the menu the port's rows "
                 "extend (%s); %s opens without them.\n",
                 retail, tree ? why.c_str() : "not complete XMLB",
                 title.c_str());
    return {};
  }
  const std::string path = std::string(saves) + "/" + std::string(kDerivedDir) +
                           "/" + std::string(dir) + name;
  if (!make_dirs(path.substr(0, path.rfind('/'))) ||
      !write_file(path, xmlb::serialise(*derived))) {
    x2_log_error("DERIVED MENU: cannot write %s: %s; %s opens without the "
                 "port's rows.\n",
                 path.c_str(), std::strerror(errno), title.c_str());
    return {};
  }
  x2_log_info("DERIVED MENU: %s is %s with the port's rows.\n", path.c_str(),
              retail);
  return path;
}

/* Each menu file's derived path, made once per run; empty when it failed. */
std::map<std::string, std::string> g_derived;

} // namespace

const char *derived_menu_replacement(const char *guest_path) {
  if (guest_path == nullptr) {
    return nullptr;
  }
  const std::string path = normalised(guest_path);
  if (path.empty()) {
    return nullptr;
  }
  static std::atomic<unsigned> made_with{0u};
  if (const unsigned now = mods::mods_in_play();
      made_with.exchange(now) != now) {
    /* The strings stay: the game may be opening a file by one. */
    static std::vector<std::map<std::string, std::string>> before;
    before.push_back(std::exchange(g_derived, {}));
  }
  if (mods::mods_more_heroes_read() && path.starts_with(kMoreHeroes.stem)) {
    std::string &file = g_derived[std::string(kMoreHeroesDir) + path];
    if (file.empty()) {
      file = derived_path(path, kMoreHeroes, kMoreHeroesDir);
    }
    return file.empty() ? nullptr : file.c_str();
  }
  const auto menu = menu_of(path);
  if (!menu) {
    return modded_file(path);
  }
  auto found = g_derived.find(menu->first);
  if (found == g_derived.end()) {
    found =
        g_derived.emplace(menu->first, derived_path(menu->first, *menu->second))
            .first;
  }
  if (!found->second.empty()) {
    return found->second.c_str();
  }
  return modded_file(menu->first);
}

} // namespace x2::native

__attribute__((constructor)) static void x2_derived_menus_register(void) {
  k32_set_asset_deriver(x2::native::derived_menu_replacement);
}

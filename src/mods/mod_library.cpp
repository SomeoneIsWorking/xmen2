#include "mod_library.hpp"

#include "mod_layout.hpp"
#include "seven_zip.hpp"
#include "x2_log.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>

#include <lucent/zip.h>

namespace x2::mods {
namespace {

namespace fs = std::filesystem;
namespace xmlb = x2::native::xmlb;

constexpr const char *kFiles = "files";
constexpr const char *kHeroes = "heroes.xmlb";
constexpr const char *kOff = "off";
constexpr const char *kRemoved = "removed";
/* Folders of the library that are no mod start with this. */
constexpr char kOwn = '.';
constexpr const char *kUnpacked = ".unpacked";
constexpr const char *kAdding = ".adding";

constexpr std::uintmax_t kLongestText = 1u << 20u;
constexpr lucent::zip::ExtractionLimits kZipLimits{
    .max_archive_bytes = 1024ULL * 1024 * 1024,
    .max_extracted_bytes = 2048ULL * 1024 * 1024,
    .max_entry_bytes = 256ULL * 1024 * 1024,
    .max_entries = 20000,
};

/* Paths are UTF-8 to the rest of the port, also on Windows. */
fs::path path_of(const std::string &utf8) {
  return {std::u8string(utf8.begin(), utf8.end())};
}
std::string text_of(const fs::path &path) {
  const std::u8string text = path.generic_u8string();
  return {text.begin(), text.end()};
}

bool marked(const fs::path &mod, const char *mark) {
  std::error_code failed;
  return fs::exists(mod / mark, failed);
}

bool mark(const fs::path &mod, const char *what, bool there) {
  std::error_code failed;
  if (!there) {
    fs::remove(mod / what, failed);
    return !failed;
  }
  return static_cast<bool>(std::ofstream(mod / what));
}

enum class Kind : std::uint8_t { Folder, Zip, SevenZip, Rar, Other };

Kind kind_of(const fs::path &source) {
  std::error_code failed;
  if (fs::is_directory(source, failed)) {
    return Kind::Folder;
  }
  std::array<char, 6> head{};
  std::ifstream(source, std::ios::binary).read(head.data(), head.size());
  const std::string_view start(head.data(), head.size());
  return start.starts_with("PK\x03\x04") ? Kind::Zip
         : start == "7z\xBC\xAF\x27\x1C" ? Kind::SevenZip
         : start.starts_with("Rar!")     ? Kind::Rar
                                         : Kind::Other;
}

/* The files under `folder`, relative to it. Links are left out. */
std::vector<std::string> files_under(const fs::path &folder) {
  std::vector<std::string> names;
  std::error_code failed;
  for (fs::recursive_directory_iterator at(folder, failed), end;
       !failed && at != end; at.increment(failed)) {
    if (at->is_regular_file(failed) && !at->is_symlink(failed)) {
      names.push_back(text_of(at->path().lexically_relative(folder)));
    }
  }
  return names;
}

std::vector<char> content_of(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

/* The heroes in the mod's texts, each once: a text nearer to the game folders
   comes first. */
Node heroes_of(const fs::path &from, const std::vector<std::string> &texts) {
  Node list{"characters", {}, {}};
  for (const std::string &text : texts) {
    std::error_code failed;
    const fs::path path = from / path_of(text);
    if (fs::file_size(path, failed) > kLongestText || failed) {
      continue;
    }
    const std::vector<char> content = content_of(path);
    for (Node &hero : hero_entries({content.data(), content.size()})) {
      const std::string name = small_letters(*hero.get("name"));
      if (std::ranges::none_of(list.children, [&](const Node &had) {
            return small_letters(*had.get("name")) == name;
          })) {
        list.children.push_back(std::move(hero));
      }
    }
  }
  return list;
}

/* Puts the laid out mod into `to`, moving out of a folder that is ours. */
bool take_in(const fs::path &from, bool ours, const ModLayout &layout,
             const fs::path &to) {
  /* Before a text moves with the files. */
  const Node heroes = heroes_of(from, layout.texts);
  std::error_code failed;
  for (const PlacedFile &file : layout.files) {
    const fs::path source = from / path_of(file.source);
    const fs::path place = to / kFiles / path_of(file.place);
    fs::create_directories(place.parent_path(), failed);
    if (ours) {
      fs::rename(source, place, failed);
    } else {
      fs::copy_file(source, place, failed);
    }
    if (failed) {
      return false;
    }
  }
  if (heroes.children.empty()) {
    return true;
  }
  const std::vector<std::uint8_t> bytes = xmlb::serialise(heroes);
  std::ofstream out(to / kHeroes, std::ios::binary);
  out.write(reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  out.close();
  return static_cast<bool>(out);
}

/* The name the player sees: the file's, or the one folder everything in it is
   in where the system hides the file's name (Android). */
std::string name_for(const fs::path &source, Kind kind,
                     const std::vector<std::string> &files) {
  std::string name =
      text_of(kind == Kind::Folder ? source.filename() : source.stem());
  if (name.starts_with(kOwn) && !files.empty()) {
    const std::string top = files.front().substr(0, files.front().find('/'));
    const bool alone = std::ranges::all_of(files, [&](const std::string &file) {
      return file.starts_with(top + "/");
    });
    name = alone ? top : "Mod";
  }
  std::ranges::replace_if(
      name,
      [](char c) {
        return static_cast<unsigned char>(c) < 0x20u ||
               std::string_view("<>:\"/\\|?*_").find(c) !=
                   std::string_view::npos;
      },
      ' ');
  const std::size_t from = name.find_first_not_of(" .");
  const std::size_t to = name.find_last_not_of(" .");
  return from == std::string::npos ? "Mod" : name.substr(from, to - from + 1u);
}

} // namespace

std::vector<Mod> ModLibrary::list() const {
  std::vector<Mod> mods;
  std::error_code failed;
  for (fs::directory_iterator at(root_, failed), end; !failed && at != end;
       at.increment(failed)) {
    std::string name = text_of(at->path().filename());
    if (at->is_directory(failed) && !name.starts_with(kOwn) &&
        !marked(at->path(), kRemoved)) {
      mods.push_back({std::move(name), !marked(at->path(), kOff)});
    }
  }
  std::ranges::sort(mods, {}, &Mod::name);
  return mods;
}

bool ModLibrary::set_on(const std::string &name, bool on) {
  return mark(root_ / path_of(name), kOff, !on);
}

bool ModLibrary::remove(const std::string &name) {
  return mark(root_ / path_of(name), kRemoved, true);
}

std::optional<std::string> ModLibrary::add(const fs::path &source,
                                           std::string &why) {
  std::error_code failed;
  const fs::path unpacked = root_ / kUnpacked;
  const fs::path adding = root_ / kAdding;
  fs::remove_all(unpacked, failed);
  fs::remove_all(adding, failed);
  fs::create_directories(adding, failed);
  if (failed) {
    why = "The folder for mods could not be made.";
    return std::nullopt;
  }
  const Kind kind = kind_of(source);
  std::vector<std::string> files;
  std::string error;
  switch (kind) {
  case Kind::Folder:
    files = files_under(source);
    break;
  case Kind::Zip: {
    std::vector<fs::path> paths;
    if (lucent::zip::extract_archive(source, unpacked, paths, error,
                                     kZipLimits)) {
      files = files_under(unpacked);
    } else {
      x2_log_error("MODS: a ZIP was refused: %s\n", error.c_str());
      error = "The ZIP is damaged or not complete.";
    }
    break;
  }
  case Kind::SevenZip:
    if (!unpack_seven_zip(source, unpacked, files, error)) {
      files.clear();
    }
    break;
  case Kind::Rar:
    error = "RAR files cannot be read here. Unpack it, then add its folder.";
    break;
  case Kind::Other:
    error = "It is not a ZIP or a 7z file.";
    break;
  }
  const bool ours = kind != Kind::Folder;
  std::string name;
  if (error.empty()) {
    const ModLayout layout = lay_out_mod(files);
    error = layout.refused;
    if (error.empty() &&
        !take_in(ours ? unpacked : source, ours, layout, adding)) {
      error = "Its files could not be put in place. The disk may be full.";
    }
  }
  if (error.empty()) {
    name = name_for(source, kind, files);
    const fs::path place = root_ / path_of(name);
    fs::remove_all(place, failed);
    fs::rename(adding, place, failed);
    if (failed) {
      error = "Its files could not be put in place.";
    }
  }
  fs::remove_all(unpacked, failed);
  fs::remove_all(adding, failed);
  if (!error.empty()) {
    why = std::move(error);
    return std::nullopt;
  }
  x2_log_info("MODS: added \"%s\", %zu file(s) in the archive.\n", name.c_str(),
              files.size());
  return name;
}

void ModLibrary::prepare() {
  std::error_code failed;
  std::vector<fs::path> archives;
  std::vector<fs::path> removed;
  for (fs::directory_iterator at(root_, failed), end; !failed && at != end;
       at.increment(failed)) {
    if (at->is_regular_file(failed)) {
      archives.push_back(at->path());
    } else if (marked(at->path(), kRemoved)) {
      removed.push_back(at->path());
    }
  }
  for (const fs::path &archive : archives) {
    if (const Kind kind = kind_of(archive);
        kind != Kind::Zip && kind != Kind::SevenZip) {
      continue;
    }
    const fs::path place = root_ / path_of(name_for(archive, Kind::Zip, {}));
    if (std::ranges::find(removed, place) != removed.end()) {
      fs::remove(archive, failed);
    } else if (!fs::exists(place, failed)) {
      if (std::string why; !add(archive, why)) {
        x2_log_error("MODS: \"%s\" was not added. %s\n",
                     text_of(archive.filename()).c_str(), why.c_str());
      }
    }
  }
  for (const fs::path &mod : removed) {
    fs::remove_all(mod, failed);
  }
}

LoadedMods ModLibrary::load() const {
  LoadedMods loaded;
  for (const Mod &mod : list()) {
    if (!mod.on) {
      continue;
    }
    const fs::path folder = root_ / path_of(mod.name);
    for (const std::string &file : files_under(folder / kFiles)) {
      loaded.files[file] = text_of(folder / kFiles / path_of(file));
    }
    if (marked(folder, kHeroes)) {
      const std::vector<char> content = content_of(folder / kHeroes);
      const auto heroes = xmlb::parse({content.begin(), content.end()});
      if (heroes) {
        std::ranges::copy(heroes->children, std::back_inserter(loaded.heroes));
      }
    }
    x2_log_info("MODS: \"%s\" is on.\n", mod.name.c_str());
  }
  return loaded;
}

} // namespace x2::mods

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
constexpr const char *kFrom = "from";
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

/* `files` lie under `from`, which holds one mod or several. */
ModLayout laid_out(const fs::path &from,
                   const std::vector<std::string> &files) {
  ModLayout layout =
      lay_out_mods(files, [&from](const std::vector<std::string> &names) {
        std::vector<std::string> texts;
        std::ranges::copy_if(names, std::back_inserter(texts),
                             [](const std::string &name) {
                               return small_letters(name).ends_with(".txt");
                             });
        std::vector<std::string> heroes;
        for (const Node &hero : heroes_of(from, texts).children) {
          heroes.push_back(small_letters(*hero.get("name")));
        }
        return heroes;
      });
  if (layout.replaced != 0u) {
    x2_log_info("MODS: %zu file(s) of one mod in the folder have the place "
                "of another's.\n",
                layout.replaced);
  }
  return layout;
}

/* A mod as the library keeps it, and not as its author packed it. */
bool taken_in(const fs::path &mod) {
  return marked(mod, kFiles) || marked(mod, kHeroes);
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
  return mod_folder_name(std::move(name));
}

} // namespace

std::vector<Mod> ModLibrary::list() const {
  std::vector<Mod> mods;
  std::error_code failed;
  for (fs::directory_iterator at(root_, failed), end; !failed && at != end;
       at.increment(failed)) {
    std::string name = text_of(at->path().filename());
    if (at->is_directory(failed) && !name.starts_with(kOwn) &&
        !marked(at->path(), kRemoved) && taken_in(at->path())) {
      const std::vector<char> from = content_of(at->path() / kFrom);
      mods.push_back({std::move(name),
                      !marked(at->path(), kOff),
                      {from.begin(), from.end()}});
    }
  }
  std::ranges::sort(mods, {}, &Mod::name);
  for (const Archive &archive : archives()) {
    const auto mod = std::ranges::find(mods, name_of(archive), &Mod::name);
    if (mod != mods.end()) {
      mod->archive = archive.file;
    }
  }
  return mods;
}

bool ModLibrary::set_on(const std::string &name, bool on) {
  return mark(root_ / path_of(name), kOff, !on);
}

bool ModLibrary::remove(const std::string &name) {
  return mark(root_ / path_of(name), kRemoved, true);
}

std::vector<Archive> ModLibrary::archives() const {
  std::vector<Archive> found;
  std::error_code failed;
  for (fs::directory_iterator at(root_, failed), end; !failed && at != end;
       at.increment(failed)) {
    std::error_code gone;
    if (!at->is_regular_file(gone) ||
        text_of(at->path().filename()).starts_with(kOwn)) {
      continue;
    }
    if (const Kind kind = kind_of(at->path());
        kind == Kind::Zip || kind == Kind::SevenZip) {
      found.push_back({text_of(at->path().filename()), at->file_size(gone),
                       at->last_write_time(gone)});
    }
  }
  std::ranges::sort(found, {}, &Archive::file);
  return found;
}

std::string ModLibrary::name_of(const Archive &archive) const {
  std::string own = text_of(path_of(archive.file).stem());
  /* Releases up to 0.5.44 wrote some characters of it as spaces. */
  std::string plain = mod_folder_name(own);
  std::error_code failed;
  return !fs::exists(root_ / path_of(own), failed) &&
                 fs::exists(root_ / path_of(plain), failed)
             ? plain
             : own;
}

bool ModLibrary::unpacked(const Archive &archive) const {
  std::error_code failed;
  return fs::exists(root_ / path_of(name_of(archive)), failed);
}

std::optional<std::string> ModLibrary::unpack(const Archive &archive,
                                              std::string &why) {
  return add_as(root_ / path_of(archive.file), name_of(archive), why);
}

std::optional<std::string> ModLibrary::add(const fs::path &source,
                                           std::string &why) {
  return add_as(source, std::nullopt, why);
}

std::optional<std::string> ModLibrary::add_as(const fs::path &source,
                                              std::optional<std::string> called,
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
    const fs::path &from = ours ? unpacked : source;
    const ModLayout layout = laid_out(from, files);
    error = layout.refused;
    if (error.empty() && !take_in(from, ours, layout, adding)) {
      error = "Its files could not be put in place. The disk may be full.";
    }
  }
  if (error.empty()) {
    const bool again = called.has_value();
    name = called ? *std::move(called) : name_for(source, kind, files);
    const fs::path place = root_ / path_of(name);
    if (again && marked(place, kOff) && !marked(place, kRemoved)) {
      mark(adding, kOff, true);
    }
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
  std::vector<fs::path> removed;
  for (fs::directory_iterator at(root_, failed), end; !failed && at != end;
       at.increment(failed)) {
    if (marked(at->path(), kRemoved)) {
      removed.push_back(at->path());
    }
  }
  for (const Archive &archive : archives()) {
    const fs::path place = root_ / path_of(name_of(archive));
    if (std::ranges::find(removed, place) != removed.end()) {
      fs::remove(root_ / path_of(archive.file), failed);
    } else if (!unpacked(archive)) {
      if (std::string why; !unpack(archive, why)) {
        x2_log_error("MODS: \"%s\" was not added. %s\n", archive.file.c_str(),
                     why.c_str());
      }
    }
  }
  for (const fs::path &mod : removed) {
    fs::remove_all(mod, failed);
  }
  std::vector<fs::path> by_hand;
  for (fs::directory_iterator at(root_, failed), end; !failed && at != end;
       at.increment(failed)) {
    if (at->is_directory(failed) &&
        !text_of(at->path().filename()).starts_with(kOwn) &&
        !taken_in(at->path())) {
      by_hand.push_back(at->path());
    }
  }
  for (const fs::path &mod : by_hand) {
    take_in_place(mod);
  }
}

/* Only what the game reads moves; the rest of the player's folder stays. */
void ModLibrary::take_in_place(const fs::path &mod) const {
  const std::string name = text_of(mod.filename());
  const ModLayout layout = laid_out(mod, files_under(mod));
  if (!layout.refused.empty()) {
    x2_log_error("MODS: the folder \"%s\" was not added. %s\n", name.c_str(),
                 layout.refused.c_str());
  } else if (!take_in(mod, true, layout, mod)) {
    x2_log_error("MODS: the files of \"%s\" could not be put in place.\n",
                 name.c_str());
  } else {
    x2_log_info("MODS: took in the folder \"%s\", %zu file(s).\n", name.c_str(),
                layout.files.size());
  }
}

LoadedMods ModLibrary::load() const {
  std::vector<std::string> names;
  for (Mod &mod : list()) {
    if (mod.on) {
      names.push_back(std::move(mod.name));
    }
  }
  return load(names);
}

LoadedMods ModLibrary::load(const std::vector<std::string> &names) const {
  LoadedMods loaded;
  loaded.names = names;
  for (const std::string &name : names) {
    const fs::path folder = root_ / path_of(name);
    std::size_t replaced = 0;
    for (const std::string &file : files_under(folder / kFiles)) {
      replaced += loaded.files
                          .insert_or_assign(
                              file, text_of(folder / kFiles / path_of(file)))
                          .second
                      ? 0u
                      : 1u;
    }
    if (marked(folder, kHeroes)) {
      const std::vector<char> content = content_of(folder / kHeroes);
      const auto heroes = xmlb::parse({content.begin(), content.end()});
      if (heroes) {
        std::ranges::copy(heroes->children, std::back_inserter(loaded.heroes));
      }
    }
    x2_log_info("MODS: \"%s\" is on; %zu of its files have the place of an "
                "earlier mod's.\n",
                name.c_str(), replaced);
  }
  return loaded;
}

std::optional<Manifest> ModLibrary::manifest(const std::string &name) const {
  const fs::path folder = root_ / path_of(name);
  std::vector<std::string> places;
  for (const std::string &file : files_under(folder / kFiles)) {
    places.push_back(std::string(kFiles) + "/" + file);
  }
  if (marked(folder, kHeroes)) {
    places.emplace_back(kHeroes);
  }
  std::ranges::sort(places);
  Manifest manifest;
  for (std::string &place : places) {
    const fs::path path = folder / path_of(place);
    std::string error;
    std::error_code failed;
    const std::uintmax_t size = fs::file_size(path, failed);
    const auto digest = lucent::content::sha256_file(path, error);
    if (failed || !digest) {
      x2_log_error("MODS: \"%s\" cannot be read: %s\n", place.c_str(),
                   failed ? failed.message().c_str() : error.c_str());
      return std::nullopt;
    }
    manifest.push_back({std::move(place), size, *digest});
  }
  return manifest;
}

std::optional<std::string> ModLibrary::take(const Manifest &manifest,
                                            const std::string &name,
                                            const std::string &from,
                                            const fs::path &things,
                                            std::string &why) {
  std::error_code failed;
  const fs::path adding = root_ / kAdding;
  fs::remove_all(adding, failed);
  bool done = true;
  for (const ManifestFile &file : manifest) {
    const fs::path place = adding / path_of(file.place);
    const fs::path thing = things / lucent::content::sha256_hex(file.digest);
    std::array<std::uint8_t, 4> start{};
    std::ifstream head(thing, std::ios::binary);
    head.read(reinterpret_cast<char *>(start.data()), start.size());
    if (starts_a_program(
            std::span(start).first(static_cast<std::size_t>(head.gcount())))) {
      fs::remove_all(adding, failed);
      why = "It holds a program.";
      return std::nullopt;
    }
    fs::create_directories(place.parent_path(), failed);
    fs::copy_file(thing, place, failed);
    done = done && !failed;
  }
  done = done && mark(adding, kOff, true) &&
         static_cast<bool>(std::ofstream(adding / kFrom) << from);
  std::string got = mod_folder_name(name);
  for (int number = 2; fs::exists(root_ / path_of(got), failed); ++number) {
    got = mod_folder_name(name) + " " + std::to_string(number);
  }
  if (done) {
    fs::rename(adding, root_ / path_of(got), failed);
  }
  if (!done || failed) {
    fs::remove_all(adding, failed);
    why = "Its files could not be put in place. The disk may be full.";
    return std::nullopt;
  }
  x2_log_info("MODS: took \"%s\" from \"%s\", %zu file(s).\n", got.c_str(),
              from.c_str(), manifest.size());
  return got;
}

} // namespace x2::mods

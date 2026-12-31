#ifndef X2_MOD_LIBRARY_HPP
#define X2_MOD_LIBRARY_HPP

#include "hero_entries.hpp"
#include "mod_manifest.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

/* The mods the player added, kept in a folder of the port's own; the install
   is never written. Each is a folder named as the player sees it:
     files/...     its files, by their place in the install, in small letters
     heroes.xmlb   the heroes it adds
     off           there while the player has it off
     from          the friend it came from
     removed       there until the next start, which deletes the folder      */
namespace x2::mods {

struct Mod {
  std::string name;
  bool on = true;
  /* The friend it was taken from; empty for one the player added. */
  std::string from;
  /* The file name of the archive beside it that it was unpacked from. */
  std::string archive{};
};

/* An archive that lies in the folder. */
struct Archive {
  std::string file;
  std::uintmax_t size = 0;
  std::filesystem::file_time_type written{};
  bool operator==(const Archive &) const = default;
};

/* What the mods that are on give the game, read once per run. */
struct LoadedMods {
  /* The host file for each place in the install. */
  std::unordered_map<std::string, std::string> files;
  std::vector<Node> heroes;
  /* The mods, in the order they count. */
  std::vector<std::string> names;
  bool empty() const { return files.empty() && heroes.empty(); }
};

class ModLibrary {
public:
  explicit ModLibrary(std::filesystem::path root) : root_(std::move(root)) {}

  const std::filesystem::path &root() const { return root_; }

  /* By name. */
  std::vector<Mod> list() const;
  bool set_on(const std::string &name, bool on);
  bool remove(const std::string &name);

  /* Adds an archive (ZIP or 7z, told by its content) or an unpacked folder. A
     mod of the same name is replaced. The mod's name, or nothing with `why`,
     for the player. */
  std::optional<std::string> add(const std::filesystem::path &source,
                                 std::string &why);

  /* At the start of a run: finishes removals and takes in the archives and
     the unpacked mods put into the folder by hand. */
  void prepare();
  std::vector<Archive> archives() const;
  /* The name of the mod an archive in the folder is unpacked as: its own
     without the ending, by which openSU finds the folder again. */
  std::string name_of(const Archive &archive) const;
  bool unpacked(const Archive &archive) const;
  /* Unpacks an archive that lies in the folder; as `add`, but a mod that is
     off stays off. */
  std::optional<std::string> unpack(const Archive &archive, std::string &why);
  /* A later mod in the list wins a file two of them have. */
  LoadedMods load() const;
  /* These mods, on or off, in this order. */
  LoadedMods load(const std::vector<std::string> &names) const;

  /* What the mod holds; none when a file of it cannot be read. */
  std::optional<Manifest> manifest(const std::string &name) const;
  /* Puts a friend's mod together from `things`, a folder of files named by
     their digest. It is off in the player's own games. The name it got, which
     is another one when a mod here has it, or nothing with `why`. */
  std::optional<std::string> take(const Manifest &manifest,
                                  const std::string &name,
                                  const std::string &from,
                                  const std::filesystem::path &things,
                                  std::string &why);

private:
  std::optional<std::string> add_as(const std::filesystem::path &source,
                                    std::optional<std::string> name,
                                    std::string &why);
  void take_in_place(const std::filesystem::path &mod) const;

  std::filesystem::path root_;
};

} // namespace x2::mods

#endif

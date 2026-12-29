#ifndef X2_MOD_LIBRARY_HPP
#define X2_MOD_LIBRARY_HPP

#include "hero_entries.hpp"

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
     removed       there until the next start, which deletes the folder      */
namespace x2::mods {

struct Mod {
  std::string name;
  bool on = true;
};

/* What the mods that are on give the game, read once per run. */
struct LoadedMods {
  /* The host file for each place in the install. */
  std::unordered_map<std::string, std::string> files;
  std::vector<Node> heroes;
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

  /* At the start of a run: finishes removals and takes in the archives put
     into the folder by hand. */
  void prepare();
  /* A later mod in the list wins a file two of them have. */
  LoadedMods load() const;

private:
  std::filesystem::path root_;
};

} // namespace x2::mods

#endif

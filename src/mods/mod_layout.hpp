#ifndef X2_MOD_LAYOUT_HPP
#define X2_MOD_LAYOUT_HPP

#include <string>
#include <string_view>
#include <vector>

/* Where the files of an unpacked mod belong in the game's own folders. */
namespace x2::mods {

struct PlacedFile {
  /* As the archive names it. */
  std::string source;
  /* In the install, in small letters: "data/talents/cable.engb". */
  std::string place;
};

struct ModLayout {
  std::vector<PlacedFile> files;
  /* The mod's text files, the nearest to its game folders first: an added
     hero's entry for the list of heroes comes in one. */
  std::vector<std::string> texts;
  /* Why the mod cannot be used, for the player; empty when it can. */
  std::string refused;
};

/* `names` are the files of the archive, relative, with "/" between. The game's
   folders nearest to the top count; what lies deeper (other versions, bonuses)
   is left out. */
ModLayout lay_out_mod(const std::vector<std::string> &names);

/* `name` as a relative path that stays inside its folder, "/" between; empty
   when it is none. */
std::string safe_relative(std::string_view name);

/* Latin letters small, the rest as it is. */
std::string small_letters(std::string_view text);

} // namespace x2::mods

#endif

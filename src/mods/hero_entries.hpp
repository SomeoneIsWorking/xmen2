#ifndef X2_HERO_ENTRIES_HPP
#define X2_HERO_ENTRIES_HPP

#include "xmlb_tree.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/* The heroes a mod adds. Its author gives each as the text to paste into the
   game's list of heroes, data/herostat:
     stats {
     name = Cable ;
        talent {
        name = might ;
        }
     }                                                                     */
namespace x2::mods {

using x2::native::xmlb::Node;

/* Every complete entry with a name in `text`. */
std::vector<Node> hero_entries(std::string_view text);

/* Whether a mod or the install has the file "actors/1801.igb". */
using FileThere = std::function<bool(const std::string &place)>;

struct HeroesWithFiles {
  std::vector<Node> heroes;
  /* "Storm (actors/0403.igb)": who cannot be in the game, and the file that is
     missing. */
  std::vector<std::string> lacking;
};

/* The game stops when a hero is chosen whose model or animations are not
   there, so such a hero is left out, and so is each costume without a model. */
HeroesWithFiles heroes_with_files(std::vector<Node> heroes,
                                  const FileThere &there);

/* The game's own heroes, and how many more there is room for behind them
   (more_heroes.hpp). */
inline constexpr std::size_t kGameHeroes = 21;
inline constexpr std::size_t kMostMoreHeroes = 20;

struct HeroesPlaced {
  /* Where each hero is in the list, by its index. */
  std::vector<std::size_t> at;
  /* The one of them who took the stand-in's place. */
  std::optional<std::size_t> added;
  /* Those who come behind the game's own. */
  std::vector<Node> more;
  /* The names of those there is no room for at all. */
  std::vector<std::string> left_out;
};

/* Puts `heroes` into `list`, the "characters" tree. Saves refer to the game's
   heroes by their place, so none of them moves: a hero takes the place of the
   one with the same name, or else of the list's stand-in, which nobody plays,
   and all others come behind. */
HeroesPlaced place_heroes(Node &list, const std::vector<Node> &heroes);

} // namespace x2::mods

#endif

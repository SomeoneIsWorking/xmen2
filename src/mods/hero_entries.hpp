#ifndef X2_HERO_ENTRIES_HPP
#define X2_HERO_ENTRIES_HPP

#include "xmlb_tree.hpp"

#include <cstddef>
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

struct HeroesPlaced {
  /* Where each hero is in the list, by its index. */
  std::vector<std::size_t> at;
  /* The one of them who took the stand-in's place. */
  std::optional<std::size_t> added;
  /* The names of those the list has no place for. */
  std::vector<std::string> left_out;
};

/* Puts `heroes` into `list`, the "characters" tree. The game holds 21 entries
   and saves refer to them by their place, so a hero takes the place of the one
   with the same name, or else of the list's stand-in, which nobody plays. */
HeroesPlaced place_heroes(Node &list, const std::vector<Node> &heroes);

} // namespace x2::mods

#endif

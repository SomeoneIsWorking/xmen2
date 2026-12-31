#ifndef X2_SAVED_HEROES_HPP
#define X2_SAVED_HEROES_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

/* The added heroes in a save. The game writes its own heroes without a name, by
   their place in the list, so the added ones follow behind the end of what it
   writes, by name. The original never reads that far. */
namespace x2::mods {

struct SavedHero {
  std::string name;
  /* What the game itself writes of a hero. */
  std::vector<std::uint8_t> bytes;
  /* Where that is in the save it was read from. */
  std::size_t at = 0;
};

/* What to put behind `save`, all the game has written; empty for no heroes. */
std::vector<std::uint8_t> heroes_section(std::span<const std::uint8_t> save,
                                         const std::vector<SavedHero> &heroes);

/* The heroes in `buffer`, a save and what follows it. None when there is no
   such part, or when it is what a longer save left behind an older one. */
std::vector<SavedHero> heroes_saved(std::span<const std::uint8_t> buffer);

} // namespace x2::mods

#endif

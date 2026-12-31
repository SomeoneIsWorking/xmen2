#ifndef X2_MORE_HEROES_HPP
#define X2_MORE_HEROES_HPP

#include <cstdint>
#include <vector>

/* Room for heroes behind the game's own 21. Its character table is made larger,
   and what the added ones need lies behind the game's part of it
   (external/xmen2-decomp/docs/notes/characters.md). Their ids follow those of
   all other characters, so none in a save or a script moves. */
namespace x2::native {

/* The ids a save knows are below this. */
inline constexpr std::uint32_t kSavedIds = 0x129u;
/* The records of the added heroes: the places from the first on, in the table's
   records of so many bytes; the mask of the handles tells the larger table. */
inline constexpr std::uint32_t kMoreRecordFirst = 84u;
inline constexpr std::uint32_t kMoreRecordMask = 0x7fu;

struct MoreHero {
  int id;
  std::uint32_t record;
  /* What the mod gives him, as the table keeps it for every hero. */
  std::uint32_t copy;
};

/* Those in the table now. */
std::vector<MoreHero> more_heroes();
bool is_more_hero(int id);

/* Makes the game's code use the larger table; false when it is not the code it
   should be. */
bool more_heroes_install();

} // namespace x2::native

#endif

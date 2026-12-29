#ifndef X2_SAVED_TEAM_HPP
#define X2_SAVED_TEAM_HPP

#include "retail_hero_table.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/* The team a save holds, by name. A hero whose mod is off or gone is in no list
   any more, and the game would play them unseen. */
namespace x2::native {

inline constexpr std::size_t kTeamHeroes = 4u;
using TeamNames = std::array<std::string, kTeamHeroes>;

/* `team` with each hero `heroes` does not have replaced by the first unlocked
   one who is not in it; their place is empty when there is none. */
TeamNames team_of_known_heroes(TeamNames team,
                               const std::vector<HeroRecord> &heroes);

/* Whether the level the map manager at `map` loads next is a save's. */
bool map_is_from_save(std::uint32_t map);

} // namespace x2::native

#endif

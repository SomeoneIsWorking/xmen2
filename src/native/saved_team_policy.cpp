#include "saved_team.hpp"

#include <algorithm>
#include <string_view>

namespace x2::native {
namespace {

/* The hero list's first record, whom nobody plays. */
constexpr std::string_view kStandIn = "default";

} // namespace

TeamNames team_of_known_heroes(TeamNames team,
                               const std::vector<HeroRecord> &heroes) {
  const auto in_team = [&team](const HeroRecord &hero) {
    return std::any_of(team.begin(), team.end(), [&](const std::string &name) {
      return find_hero({hero}, name) != nullptr;
    });
  };
  for (std::string &name : team) {
    if (name.empty() || find_hero(heroes, name) != nullptr) {
      continue;
    }
    name.clear();
    for (const HeroRecord &hero : heroes) {
      if (hero.unlocked && hero.stats != 0u && hero.name != kStandIn &&
          !in_team(hero)) {
        name = hero.name;
        break;
      }
    }
  }
  return team;
}

} // namespace x2::native

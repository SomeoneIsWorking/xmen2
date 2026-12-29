/* A save made with a mod's hero, opened without the mod: nobody unseen is in
   the team. */
#include "saved_team.hpp"

#include <cstdio>
#include <cstdlib>

using namespace x2::native;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

static HeroRecord hero(const char *name, bool unlocked) {
  HeroRecord out;
  out.name = name;
  out.unlocked = unlocked;
  out.stats = 1u;
  return out;
}

int main() {
  std::vector<HeroRecord> heroes{hero("default", true), hero("Cyclops", true),
                                 hero("Gambit", false), hero("Rogue", true),
                                 hero("Storm", true)};
  CHECK((team_of_known_heroes({"cable", "cyclops", "", "rogue"}, heroes) ==
         TeamNames{"Storm", "cyclops", "", "rogue"}));
  CHECK((team_of_known_heroes({"cable", "cyclops", "storm", "rogue"}, heroes) ==
         TeamNames{"", "cyclops", "storm", "rogue"}));
  heroes.push_back(hero("Cable", true));
  CHECK((team_of_known_heroes({"cable", "cyclops", "", "rogue"}, heroes) ==
         TeamNames{"cable", "cyclops", "", "rogue"}));
  std::puts("test_saved_team: passed");
}

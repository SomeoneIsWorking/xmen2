#ifndef X2_ADDED_HERO_HPP
#define X2_ADDED_HERO_HPP

#include <array>
#include <cstdint>
#include <string_view>

/* What a save says about a hero whom a mod added. Saves tell the heroes by
   their place in the list only, so one made without the mod gives the hero what
   the stand-in had there: 1 in every number, no skills, powers of no hero. */
namespace x2::mods {

/* Strength, speed, body and mind. */
using HeroNumbers = std::array<std::uint8_t, 4>;

enum class HeroInSave : std::uint8_t {
  Own,            /* the hero's */
  StandIn,        /* the stand-in's */
  StandInsPlayed, /* the stand-in's, and played since with the hero's looks */
};

/* `own` is what the mod gives the hero; `skills` how many the save holds. */
HeroInSave hero_in_save(const HeroNumbers &saved, const HeroNumbers &own,
                        unsigned level, unsigned skills);

/* `saved` as it had been from the hero's own numbers on. */
HeroNumbers from_own_numbers(const HeroNumbers &saved, const HeroNumbers &own);

/* A power that the stand-in's buttons have, and no hero. */
bool stand_ins_power(std::string_view power);

} // namespace x2::mods

#endif

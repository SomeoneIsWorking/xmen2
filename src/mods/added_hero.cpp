#include "added_hero.hpp"

#include <algorithm>
#include <numeric>

namespace x2::mods {
namespace {

/* A level brings at most this many points for the four numbers. */
constexpr unsigned kPointsOfALevel = 5u;

} // namespace

HeroInSave hero_in_save(const HeroNumbers &saved, const HeroNumbers &own,
                        unsigned level, unsigned skills) {
  bool less = false;
  for (std::size_t i = 0; i < saved.size(); ++i) {
    less = less || saved[i] < own[i];
  }
  const unsigned sum = std::accumulate(saved.begin(), saved.end(), 0u);
  /* Another mod's hero from the same place started with more. */
  if (!less || sum > saved.size() + kPointsOfALevel * level) {
    return HeroInSave::Own;
  }
  return skills <= 1u ? HeroInSave::StandIn : HeroInSave::StandInsPlayed;
}

HeroNumbers from_own_numbers(const HeroNumbers &saved, const HeroNumbers &own) {
  HeroNumbers out{};
  for (std::size_t i = 0; i < saved.size(); ++i) {
    const int points = std::max(0, saved[i] - 1);
    out[i] = static_cast<std::uint8_t>(std::min(255, own[i] + points));
  }
  return out;
}

bool stand_ins_power(std::string_view power) {
  return power == "power_attack" || power == "power_smash" ||
         power == "power_boost" || power == "power_xtreme";
}

} // namespace x2::mods

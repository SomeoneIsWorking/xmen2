#ifndef X2_TEAM_HERO_BACK_HPP
#define X2_TEAM_HERO_BACK_HPP

#include <cstdint>

struct X86pCpu;

namespace x2::native {

/* RT turns the team menu to the next hero, but retail gives a pad no button
   for the previous one (menus.md, "The team menu"). Called before CMenuTeam's
   update; posts that action for a press of LT on the stats, gear and AI tabs.
   On the skills tab LT is Details. */
void team_hero_back(const X86pCpu &cpu, std::uint32_t menu);

} // namespace x2::native

#endif

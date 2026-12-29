#pragma once

struct X86pCpu;

namespace x2::mods {

/* Before a save is read: with a changed mod the game is put back as at its
   start first, so its list of heroes can be made anew. */
void reset_for_load(const X86pCpu *cpu);
/* After that save's level: the reset took the party from its player, and the
   game hands it out only when a game is started. */
void control_after_load(const X86pCpu *cpu);

} // namespace x2::mods

#pragma once

struct X86pCpu;

namespace x2::native {

/* Supply the retail title-screen player-selection contract when boot skips
   that presentation. This selects the port's primary local player through
   CPadManager's own setter and verifies the manager accepted it. */
int boot_player_select_primary(struct X86pCpu *source, unsigned primary_player);

/* Before a loaded save and its level are put back: the game gives the party to
   CPadManager's current player. A menu leaves none until an input picks one
   again, so without one it is the first player, and no level is loaded with
   nobody in control. */
void load_player_select(struct X86pCpu *source);

} // namespace x2::native

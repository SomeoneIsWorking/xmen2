#pragma once

namespace x2::input {

/* Process-lifetime assignments for pads without a persistent serial/path.
   They bind the current live GUID, never an inventory slot, and are never
   part of Settings serialization. Assigning to a held player moves the
   displaced pad to the seat the assigned pad left. */
int transient_controller_assign(int pad, unsigned player);
/* The same assignment, made because the pad arrived to a vacant player rather
   than because anyone chose it (player_input.cpp). Touch may take that seat:
   the device the player is touching now decides. Any later assignment of
   the seat is a choice again. */
int transient_controller_assign_on_arrival(int pad, unsigned player);
int transient_controller_given_on_arrival(unsigned player);
/* Moves `from`'s session assignment to an unassigned `to`. */
int transient_controller_move(unsigned from, unsigned to);
void transient_controller_clear_player(unsigned player);
int transient_controller_has_assignment(unsigned player);
int transient_controller_resolve(unsigned player);
int transient_controller_player_for_pad(int pad);
const char *transient_controller_id(unsigned player);
void transient_controller_reset(void);

} // namespace x2::input

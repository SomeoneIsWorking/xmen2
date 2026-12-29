#pragma once

#include "settings.h"

#include <cstdint>

struct X86pCpu;

namespace x2::input {

/* Publish persisted player/device ownership and mappings into the game's
   master, working and menu binding sets. Safe at the DirectInput frame pump. */
void player_input_sync(struct X86pCpu *cpu);

/* The last assignment published into the guest. Prompt mode must follow this
   resolved owner, not whether an unrelated or unassigned pad is connected. */
int player_input_uses_gamepad(unsigned player);
int player_input_resolved_pad(unsigned player);
int player_input_pad_is_active_source(int pad);

/* The game's own slot-0 binding for `row`, read from its master set before
   any profile override is published. 0 until the guest has built that set. */
int player_input_game_keyboard_binding(unsigned row, uint32_t *kind,
                                       uint32_t *code);

/* The DirectInput key `row` has in a set of keys; 0 for none. */
uint32_t player_input_key(const x2::config::Settings &settings, unsigned set,
                          unsigned row);

} // namespace x2::input

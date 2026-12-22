#ifndef X2_PAD_BINDING_ROWS_HPP
#define X2_PAD_BINDING_ROWS_HPP

#include "settings.h"

#include <cstdint>
#include <vector>

/* A player's controller buttons: which actions a controller can hold, the
   physical code each resolves to, and changing one. Codes are the game's
   own (XMen2.exe FUN_006281f0): 1..10 signed axes, 0x11..0x14 the d-pad,
   0x15.. the buttons. */
namespace x2::input {

/* The binding rows a controller is offered, in screen order: every action of
   the console layout, and Call Allies, which that layout leaves unbound. */
const std::vector<unsigned> &pad_binding_rows();

/* The code `row` has in `profile`: the player's own, else the console
   layout's. 0 is unbound. */
std::uint32_t pad_binding_code(const x2::config::PadProfile &profile,
                               unsigned row);

/* Gives `row` the button `code`. An action that held it takes the button
   `row` gives up, so none is lost by a change. */
void pad_binding_assign(x2::config::PadProfile &profile, unsigned row,
                        std::uint32_t code);
/* Gives `row` its console button back, by the same trade. */
void pad_binding_restore(x2::config::PadProfile &profile, unsigned row);

/* The name of `code` on an Xbox controller. */
const char *pad_code_name(std::uint32_t code);

} // namespace x2::input

#endif

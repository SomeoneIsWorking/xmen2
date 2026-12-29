#ifndef X2_PAD_BINDING_ROWS_HPP
#define X2_PAD_BINDING_ROWS_HPP

#include "settings.h"

#include <cstdint>
#include <vector>

/* A player's controller buttons: which actions a controller can rebind, the
   physical code each resolves to, and changing one. Codes are the game's
   own (XMen2.exe FUN_006281f0): 1..10 signed axes, 0x11..0x14 the d-pad,
   0x15.. the buttons, the triggers after the ten a 360 pad has.

   What has a direction keeps it: the sticks move the hero and the camera, the
   d-pad picks the hero on that side of the portraits, and with Use Powers held
   A, B, X and Y each cast the power drawn on their side. */
namespace x2::input {

/* Button 0. */
inline constexpr std::uint32_t kPadFirstButton = 0x15u;
inline constexpr std::uint32_t kPadLeftShoulder = 0x19u;
inline constexpr std::uint32_t kPadLeftTrigger = 0x1fu;
inline constexpr std::uint32_t kPadRightTrigger = 0x20u;
/* The binding row of Use Powers. */
inline constexpr unsigned kPowerRow = 8u;

/* The binding rows a player can rebind, in row order: the console layout's
   actions without a direction, and Call Allies, which it has no button for. */
const std::vector<unsigned> &pad_binding_rows();

/* The code `row` has in `profile`: the player's own, else the port's layout's
   (the console's, with the energy pack on LB and Call Allies on LT). 0 is
   unbound. */
std::uint32_t pad_binding_code(const x2::config::PadProfile &profile,
                               unsigned row);

/* Gives `row` the button `code`. An action that held it takes the button
   `row` gives up, so none is lost by a change. False, and nothing changes,
   for a stick, the d-pad, and a trade that puts Use Powers on a button that
   casts one. */
bool pad_binding_assign(x2::config::PadProfile &profile, unsigned row,
                        std::uint32_t code);
/* Gives `row` its button in the port's layout back, by the same trade. */
bool pad_binding_restore(x2::config::PadProfile &profile, unsigned row);

/* `profile` while Use Powers is held: A, B, X and Y are the four powers and
   nothing else. */
x2::config::PadProfile pad_power_layout(const x2::config::PadProfile &profile);

/* What every controller has in a menu, whatever its player chose for a fight:
   the console layout, and LB for the menus' "previous" action, which the game
   gives a key only (menus.md, "The team menu"). */
x2::config::PadProfile pad_menu_layout();

/* The name of `code` on an Xbox controller. */
const char *pad_code_name(std::uint32_t code);

} // namespace x2::input

#endif

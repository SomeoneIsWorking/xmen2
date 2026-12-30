#ifndef X2_GAME_LIMITS_HPP
#define X2_GAME_LIMITS_HPP

namespace x2::native {

/* Puts the port's own numbers in place of limits the game keeps inside its
   instructions, in the mapped game before any of its code runs. False, with
   the reason in the log, when the game does not hold the original number where
   it belongs. */
bool game_limits_install();

} // namespace x2::native

#endif

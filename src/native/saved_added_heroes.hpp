#ifndef X2_SAVED_ADDED_HEROES_HPP
#define X2_SAVED_ADDED_HEROES_HPP

/* The added heroes in the game's saves (saved_heroes.hpp). */
namespace x2::native {

/* The save's heroes whose mods are off are kept for the next save. Not when
   another game begins. */
void forget_heroes_of_the_save();

} // namespace x2::native

#endif

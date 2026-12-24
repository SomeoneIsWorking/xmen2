#ifndef X2_OPTIONS_VOLUME_BAR_HPP
#define X2_OPTIONS_VOLUME_BAR_HPP

#include "../input/touch_cards.hpp"
#include "guest_call.hpp"

#include <cstdint>
#include <optional>

/* The game's volume bar (CMenuItemBar) in a row of Options' pages: its own
   sprite and colour, moved into the row over a track of its full length. */
namespace x2::native {

/* A bar of a menu Options draws: its box, or none to leave it out. */
struct VolumeBarPlace {
  std::optional<input::SceneBox> box;
  /* The level of a setting of the port's own, which borrows the bar. */
  std::optional<float> level;
};
/* Where Options' screen puts the bar `self`; nothing for another menu's. */
std::optional<VolumeBarPlace> options_screen_bar(std::uint32_t self);

/* The bar's level from 0 to 1, refreshed from its gamevar. */
float volume_bar_level(guest::GuestCall &call, std::uint32_t self);

} // namespace x2::native

#endif

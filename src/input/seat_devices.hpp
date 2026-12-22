#ifndef X2_SEAT_DEVICES_HPP
#define X2_SEAT_DEVICES_HPP

#include "controller_assignment_rows.hpp"
#include "settings.h"

#include <cstdint>
#include <optional>
#include <string>

/* A player's seat and the devices that player holds: one of the keyboard
   profiles, one controller, both or neither. */
namespace x2::input {

/* The keyboard profile `seat` holds. */
std::optional<unsigned> seat_keyboard(const x2::config::Settings &settings,
                                      unsigned seat);
/* Steps `seat` through the profiles no other player holds, and none where
   the seat may be left without one. */
bool step_seat_keyboard(x2::config::Settings &settings, unsigned seat,
                        int direction, std::string *why);

/* The controller `seat` holds, connected or not. */
std::optional<ControllerAssignmentRow>
seat_controller(const x2::config::Settings &settings, unsigned seat);
/* Gives `seat` the controller whose SDL joystick id is `joystick`, from
   whoever held it. False with `why` for one that cannot be held, as the
   port's own virtual pad. */
bool take_seat_controller(x2::config::Settings &settings, unsigned seat,
                          std::uint32_t joystick, std::string *why);
/* Lets `seat`'s controller go; nothing to do is a success. */
bool release_seat_controller(x2::config::Settings &settings, unsigned seat,
                             std::string *why);

} // namespace x2::input

#endif

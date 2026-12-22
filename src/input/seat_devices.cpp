#include "seat_devices.hpp"

#include "dinput_pad.h"
#include "dinput_pad_virtual.h"

#include <vector>

namespace x2::input {

std::optional<unsigned> seat_keyboard(const x2::config::Settings &settings,
                                      unsigned seat) {
  const int profile = settings_player_keyboard(&settings, seat);
  return profile < 0 ? std::nullopt
                     : std::optional(static_cast<unsigned>(profile));
}

bool step_seat_keyboard(x2::config::Settings &settings, unsigned seat,
                        int direction, std::string *why) {
  const auto held = seat_keyboard(settings, seat);
  /* None, then the profiles this player may hold. Player 1 always keeps a
     device (input_assignments_valid), so has None only beside a controller. */
  std::vector<int> choices;
  if (seat != 0u || settings_player_controller(&settings, seat) != nullptr) {
    choices.push_back(-1);
  }
  std::size_t at = 0;
  for (unsigned i = 0; i < x2::config::kSettingsKeyboardProfiles; ++i) {
    const int owner = settings.keyboard_player[i];
    if (owner == static_cast<int>(seat) || owner < 0) {
      if (held == i) {
        at = choices.size();
      }
      choices.push_back(static_cast<int>(i));
    }
  }
  const std::size_t count = choices.size();
  if (count == 0u) {
    *why = "every keyboard is another player's";
    return false;
  }
  const int next = choices[(at + (direction < 0 ? count - 1u : 1u)) % count];
  if (next < 0) {
    return !held || assign_keyboard(settings, *held, -1, why);
  }
  return assign_keyboard(settings, static_cast<unsigned>(next),
                         static_cast<int>(seat), why);
}

std::optional<ControllerAssignmentRow>
seat_controller(const x2::config::Settings &settings, unsigned seat) {
  for (const ControllerAssignmentRow &row :
       controller_assignment_rows(settings)) {
    if (row.owner == static_cast<int>(seat)) {
      return row;
    }
  }
  return std::nullopt;
}

bool take_seat_controller(x2::config::Settings &settings, unsigned seat,
                          std::uint32_t joystick, std::string *why) {
  const int pad = dinput_pad_for_joystick_id(joystick);
  if (pad < 0 || pad == dinput_pad_virtual_slot()) {
    *why = "not a controller a player can hold";
    return false;
  }
  for (const ControllerAssignmentRow &row :
       controller_assignment_rows(settings)) {
    if (row.pad == pad) {
      return row.owner == static_cast<int>(seat) ||
             assign_controller(settings, row, static_cast<int>(seat), why);
    }
  }
  *why = "the controller is not connected";
  return false;
}

bool release_seat_controller(x2::config::Settings &settings, unsigned seat,
                             std::string *why) {
  const auto held = seat_controller(settings, seat);
  return !held || assign_controller(settings, *held, -1, why);
}

} // namespace x2::input

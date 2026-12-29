#include "pad_binding_rows.hpp"

#include "binding_rows.h"
#include "xbox_defaults.h"

#include <algorithm>

namespace x2::input {
namespace {

/* The PC's Solo row: "Call Allies" in a fight, "previous" in a menu. */
constexpr unsigned kCallAllies = 11u;
constexpr unsigned kEnergyPack = 9u;
/* Attack, Smash, Jump and Use, which cast the powers. */
constexpr unsigned kFirstFaceRow = 4u;
constexpr unsigned kLastFaceRow = 7u;

bool is_button(std::uint32_t code) {
  return code >= 0x15u && code <= kPadRightTrigger;
}

bool is_face_button(std::uint32_t code) {
  return code >= 0x15u && code <= 0x18u;
}

std::uint32_t console_code(unsigned row) {
  std::size_t count = 0;
  const x2::native::XboxDefaultBinding *defaults =
      x2::native::xbox_default_bindings(&count);
  for (std::size_t i = 0; i < count; ++i) {
    if (defaults[i].binding == row) {
      return defaults[i].code;
    }
  }
  return 0u;
}

bool holds(const x2::config::PadProfile &profile, std::uint32_t code) {
  for (unsigned row = 0; row < INPUT_BINDING_ROWS; ++row) {
    if (profile.set[row] != 0u && profile.code[row] == code) {
      return true;
    }
  }
  return false;
}

/* The port's layout: the console's, with the energy pack on LB beside the
   health pack on RB, and Call Allies, which the console has no button for, on
   LT. A player whose own choice took LB before LB was the energy pack's keeps
   that pack on LT. */
std::uint32_t layout_code(const x2::config::PadProfile &profile, unsigned row) {
  const bool shoulder_taken = holds(profile, kPadLeftShoulder);
  if (row == kEnergyPack) {
    return shoulder_taken ? kPadLeftTrigger : kPadLeftShoulder;
  }
  if (row == kCallAllies) {
    const bool pack_on_trigger =
        profile.set[kEnergyPack] == 0u && shoulder_taken;
    return pack_on_trigger || holds(profile, kPadLeftTrigger) ? 0u
                                                              : kPadLeftTrigger;
  }
  return console_code(row);
}

bool can_rebind(unsigned row) {
  return row == kCallAllies || is_button(console_code(row));
}

std::vector<unsigned> make_rows() {
  std::vector<unsigned> rows;
  for (unsigned row = 0; row < INPUT_BINDING_ROWS; ++row) {
    if (can_rebind(row)) {
      rows.push_back(row);
    }
  }
  return rows;
}

void put(x2::config::PadProfile &profile, unsigned row, std::uint32_t code) {
  profile.set[row] = 0u;
  const bool own = code != layout_code(profile, row);
  profile.set[row] = own ? 1u : 0u;
  profile.code[row] = own ? static_cast<std::uint8_t>(code) : 0u;
}

} // namespace

const std::vector<unsigned> &pad_binding_rows() {
  static const std::vector<unsigned> rows = make_rows();
  return rows;
}

std::uint32_t pad_binding_code(const x2::config::PadProfile &profile,
                               unsigned row) {
  if (row >= INPUT_BINDING_ROWS) {
    return 0u;
  }
  return profile.set[row] != 0u && can_rebind(row) ? profile.code[row]
                                                   : layout_code(profile, row);
}

bool pad_binding_assign(x2::config::PadProfile &profile, unsigned row,
                        std::uint32_t code) {
  if (row >= INPUT_BINDING_ROWS || !can_rebind(row) ||
      (code != 0u && !is_button(code))) {
    return false;
  }
  x2::config::PadProfile changed = profile;
  const std::uint32_t given_up = pad_binding_code(profile, row);
  if (code != 0u && code != given_up) {
    for (const unsigned other : pad_binding_rows()) {
      if (other != row && pad_binding_code(profile, other) == code) {
        put(changed, other, given_up);
      }
    }
  }
  put(changed, row, code);
  /* One that ends on its own button is nobody's choice any more. */
  for (const unsigned other : pad_binding_rows()) {
    put(changed, other, pad_binding_code(changed, other));
  }
  if (is_face_button(pad_binding_code(changed, kPowerRow))) {
    return false;
  }
  profile = changed;
  return true;
}

bool pad_binding_restore(x2::config::PadProfile &profile, unsigned row) {
  return pad_binding_assign(profile, row,
                            layout_code(x2::config::PadProfile{}, row));
}

x2::config::PadProfile pad_power_layout(const x2::config::PadProfile &profile) {
  x2::config::PadProfile out = profile;
  for (const unsigned row : pad_binding_rows()) {
    if (row >= kFirstFaceRow && row <= kLastFaceRow) {
      put(out, row, console_code(row));
    } else if (is_face_button(pad_binding_code(profile, row))) {
      put(out, row, 0u);
    }
  }
  return out;
}

x2::config::PadProfile pad_menu_layout() {
  x2::config::PadProfile out{};
  put(out, kCallAllies, kPadLeftShoulder);
  put(out, kEnergyPack, kPadLeftTrigger);
  return out;
}

} // namespace x2::input

#include "pad_binding_rows.hpp"

#include "binding_rows.h"
#include "xbox_defaults.h"

#include <algorithm>

namespace x2::input {
namespace {

/* The PC's Solo row: "Call Allies" in a fight, "previous" in a menu. */
constexpr unsigned kCallAllies = 11u;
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
  const bool own = code != console_code(row);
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
                                                   : console_code(row);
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
  if (is_face_button(pad_binding_code(changed, kPowerRow))) {
    return false;
  }
  profile = changed;
  return true;
}

bool pad_binding_restore(x2::config::PadProfile &profile, unsigned row) {
  return pad_binding_assign(profile, row, console_code(row));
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
  return out;
}

} // namespace x2::input

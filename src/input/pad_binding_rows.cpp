#include "pad_binding_rows.hpp"

#include "binding_rows.h"
#include "xbox_defaults.h"

namespace x2::input {
namespace {

/* The PC's Solo row, "Call Allies". */
constexpr unsigned kCallAllies = 11u;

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

std::vector<unsigned> make_rows() {
  std::vector<unsigned> rows;
  for (unsigned row = 0; row < INPUT_BINDING_ROWS; ++row) {
    if (row == kCallAllies || console_code(row) != 0u) {
      rows.push_back(row);
    }
  }
  return rows;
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
  return profile.set[row] != 0u ? profile.code[row] : console_code(row);
}

void pad_binding_assign(x2::config::PadProfile &profile, unsigned row,
                        std::uint32_t code) {
  if (row >= INPUT_BINDING_ROWS) {
    return;
  }
  const auto put = [&profile](unsigned at, std::uint32_t value) {
    const bool own = value != console_code(at);
    profile.set[at] = own ? 1u : 0u;
    profile.code[at] = own ? static_cast<std::uint8_t>(value) : 0u;
  };
  const std::uint32_t given_up = pad_binding_code(profile, row);
  if (code != 0u && code != given_up) {
    for (const unsigned other : pad_binding_rows()) {
      if (other != row && pad_binding_code(profile, other) == code) {
        put(other, given_up);
      }
    }
  }
  put(row, code);
}

void pad_binding_restore(x2::config::PadProfile &profile, unsigned row) {
  pad_binding_assign(profile, row, console_code(row));
}

} // namespace x2::input

#include "pad_binding_rows.hpp"

namespace x2::input {

const char *pad_code_name(std::uint32_t code) {
  static const char *const kAxes[] = {"Left Stick Right",  "Left Stick Left",
                                      "Left Stick Down",   "Left Stick Up",
                                      "Left Trigger",      "Right Trigger",
                                      "Right Stick Right", "Right Stick Left",
                                      "Right Stick Down",  "Right Stick Up"};
  static const char *const kPov[] = {"D-pad Right", "D-pad Left", "D-pad Down",
                                     "D-pad Up"};
  static const char *const kButtons[] = {
      "A",    "B",     "X",          "Y",           "LB", "RB",
      "Back", "Start", "Left Stick", "Right Stick", "LT", "RT"};
  if (code >= 1u && code <= 10u) {
    return kAxes[code - 1u];
  }
  if (code >= 0x11u && code <= 0x14u) {
    return kPov[code - 0x11u];
  }
  if (code >= 0x15u && code <= kPadRightTrigger) {
    return kButtons[code - 0x15u];
  }
  return "Unbound";
}

} // namespace x2::input

#include "pad_event_code.hpp"

#include "pad_binding_rows.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdlib>

namespace x2::input {
namespace {

struct ButtonCode {
  SDL_GamepadButton button;
  std::uint32_t code;
};
constexpr std::array<ButtonCode, 14> kButtons = {{
    {SDL_GAMEPAD_BUTTON_SOUTH, 0x15u},
    {SDL_GAMEPAD_BUTTON_EAST, 0x16u},
    {SDL_GAMEPAD_BUTTON_WEST, 0x17u},
    {SDL_GAMEPAD_BUTTON_NORTH, 0x18u},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 0x19u},
    {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 0x1au},
    {SDL_GAMEPAD_BUTTON_BACK, 0x1bu},
    {SDL_GAMEPAD_BUTTON_START, 0x1cu},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, 0x1du},
    {SDL_GAMEPAD_BUTTON_RIGHT_STICK, 0x1eu},
    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0x11u},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, 0x12u},
    {SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0x13u},
    {SDL_GAMEPAD_BUTTON_DPAD_UP, 0x14u},
}};

/* An axis' codes pushed positive and negative; a trigger only goes
   positive. */
struct AxisCode {
  SDL_GamepadAxis axis;
  std::uint32_t positive;
  std::uint32_t negative;
};
constexpr std::array<AxisCode, 6> kAxes = {{
    {SDL_GAMEPAD_AXIS_LEFTX, 1u, 2u},
    {SDL_GAMEPAD_AXIS_LEFTY, 3u, 4u},
    {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, kPadLeftTrigger, 0u},
    {SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, kPadRightTrigger, 0u},
    {SDL_GAMEPAD_AXIS_RIGHTX, 7u, 8u},
    {SDL_GAMEPAD_AXIS_RIGHTY, 9u, 10u},
}};

/* Chosen past this much of the travel, let go of below the second. */
constexpr int kPushed = 20000;
constexpr int kReleased = 10000;

} // namespace

std::optional<std::uint32_t> pad_event_code(const SDL_Event &event) {
  if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
    for (const ButtonCode &known : kButtons) {
      if (event.gbutton.button == known.button) {
        return known.code;
      }
    }
  } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
             std::abs(static_cast<int>(event.gaxis.value)) >= kPushed) {
    for (const AxisCode &known : kAxes) {
      if (event.gaxis.axis == known.axis) {
        const std::uint32_t code =
            event.gaxis.value > 0 ? known.positive : known.negative;
        return code != 0u ? std::optional(code) : std::nullopt;
      }
    }
  }
  return std::nullopt;
}

bool pad_event_released(const SDL_Event &event, std::uint32_t code) {
  if (event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
    for (const ButtonCode &known : kButtons) {
      if (known.code == code) {
        return event.gbutton.button == known.button;
      }
    }
  } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
             std::abs(static_cast<int>(event.gaxis.value)) < kReleased) {
    for (const AxisCode &known : kAxes) {
      if (known.positive == code || known.negative == code) {
        return event.gaxis.axis == known.axis;
      }
    }
  }
  return false;
}

} // namespace x2::input

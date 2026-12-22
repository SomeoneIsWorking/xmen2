#ifndef X2_PAD_EVENT_CODE_HPP
#define X2_PAD_EVENT_CODE_HPP

#include <cstdint>
#include <optional>

union SDL_Event;

/* A host gamepad event as the game's physical code (pad_binding_rows.hpp),
   the way dinput_pad_sample.cpp presents that control to the game. */
namespace x2::input {

/* The control this event presses: a button down, or a trigger or stick
   pushed past the middle of its travel. */
std::optional<std::uint32_t> pad_event_code(const SDL_Event &event);
/* Whether this event lets go of the control `code`. */
bool pad_event_released(const SDL_Event &event, std::uint32_t code);

} // namespace x2::input

#endif

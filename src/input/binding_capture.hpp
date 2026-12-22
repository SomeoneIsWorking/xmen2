#ifndef X2_BINDING_CAPTURE_HPP
#define X2_BINDING_CAPTURE_HPP

#include <optional>

union SDL_Event;

/* Rebinding one action of a keyboard profile or of a player's controller, or
   giving a player the controller in their hands.
   A keyboard action takes the next key; Delete unbinds it, and Escape, a
   click, a tap or a pad button cancels. A controller action takes the next
   button, trigger or stick direction, and a seat the controller it is
   pressed on; a key, a click, a tap or kPadWaitSeconds without one cancels,
   as every button is a choice. From begin until that key or button is
   released every host input event is taken here, and the game reads no input,
   so neither the key nor the release reaches the menu that started the
   capture. */
namespace x2::input {

enum class CaptureDevice { Keyboard, Controller, Seat };

struct CaptureTarget {
  CaptureDevice device;
  /* The keyboard profile, or the player whose controller it is. */
  unsigned profile;
  /* The action; unused for a seat. */
  unsigned row;
};

inline constexpr unsigned kPadWaitSeconds = 6u;

void binding_capture_begin(CaptureTarget target);
/* The row waiting for its key, if any. */
std::optional<CaptureTarget> binding_capture_target();
/* Whole seconds a controller wait has left, at least 1. */
unsigned binding_capture_seconds_left();
/* True while waiting for a key or for the release of the one that ended it. */
bool binding_capture_active();
/* Host event pump: true when `event` belongs to the capture. */
bool binding_capture_event(const SDL_Event &event);

} // namespace x2::input

#endif

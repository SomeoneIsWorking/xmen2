#ifndef X2_DEVICE_START_HPP
#define X2_DEVICE_START_HPP

#include "settings.h"

#include "x86rt.h"

#include <cstdint>

/* What each device does this frame, read before the game reads any: whose is
   used, and what Start on it means. Start on a device that plays for nobody,
   or for a player 1 who last used another, asks whether it goes on as player
   1 or joins as the next player. While that question is up its device answers
   it, or a tap or click, and the game reads no device. */
namespace x2::input {

struct DeviceStartFrame {
  /* Players in the game, bit n; one on another machine counts too. */
  std::uint8_t playing = 0u;
  /* A level is being played and no menu, popup or cutscene is up. */
  bool in_play = false;
  /* Something else takes the devices: a binding capture or driven menus. */
  bool taken = false;
};

/* Once a frame. The players whose device pressed Start to join, bit n. */
std::uint8_t device_start_service(const CPU &cpu,
                                  x2::config::Settings &settings,
                                  const DeviceStartFrame &frame);
/* The keyboard as the game is about to read it; emptied when the game is not
   to have it. */
void device_start_keyboard(unsigned char *state, unsigned bytes);
/* The game is not to have pad `pad`, whose DIJOYSTATE2 is `state`. */
bool device_start_withholds(int pad, const unsigned char *state,
                            unsigned bytes);

} // namespace x2::input

#endif

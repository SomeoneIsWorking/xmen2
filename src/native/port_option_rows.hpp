#ifndef X2_PORT_OPTION_ROWS_HPP
#define X2_PORT_OPTION_ROWS_HPP

#include "pad_make.h"
#include "port_option_catalog.hpp"
#include "x86rt.h"

#include <cstdint>
#include <string>

struct SDL_Window;

/* What the rows of Options (port_option_catalog.hpp) read and change. */
namespace x2::native {

/* The player whose devices, keys and buttons the seat's pages show. */
void port_option_show_seat(unsigned seat);
unsigned port_option_seat();
/* The first of the mods the rows for them stand for. */
void port_option_show_mods(unsigned first);

/* The row stands for something now; a row of the Devices page may not. */
bool port_option_shown(const PortOptionRow &row);
/* Its label, or the name of the device it stands for. */
std::string port_option_label(const PortOptionRow &row);
/* The device it stands for was used just now. */
bool port_option_in_use(const PortOptionRow &row);
/* A port row's value in words; a game setting's is read off its own item
   (options_screen.hpp). */
std::string port_option_value(const PortOptionRow &row);
/* How full a slider is, from 0 to 1. */
float port_option_level(const PortOptionRow &row);
/* The same for the game's font, a key on its cap. */
std::string port_option_drawn_value(const PortOptionRow &row);
/* The font's glyph of the button `row` shows; 0 for its value in words. */
std::uint8_t port_option_glyph(const PortOptionRow &row);
/* Whose marks the buttons of the shown seat's page carry. */
PadMake port_option_make();
/* The pad code `row`'s action has on the shown seat's controller; 0 for any
   other row. */
std::uint32_t port_option_pad_code(const PortOptionRow &row);

/* The player chose `row` on the guest thread, +1 its next value and -1
   the previous: a binding waits for its key or button (+1) or gives it back
   (-1), a game setting runs its own console command, every other step is
   queued for port_options_service. A link is the screen's
   (options_screen.hpp). */
void port_option_choose(const CPU &cpu, const PortOptionRow &row,
                        int direction);
/* Writes the game's own settings to its settings.dat, as Accept on retail
   Options did, without closing the menu. */
void port_option_save_retail(const CPU &cpu);
/* Applies the queued steps between frames on the host's event pump, where
   a live resolution change may reset the device, and saves them. */
void port_options_service(SDL_Window *window);

} // namespace x2::native

#endif

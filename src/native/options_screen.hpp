#ifndef X2_OPTIONS_SCREEN_HPP
#define X2_OPTIONS_SCREEN_HPP

#include "../input/touch_cards.hpp"
#include "port_option_catalog.hpp"
#include "x86rt.h"

#include <cstdint>
#include <optional>
#include <string_view>

/* CMenuOptions as the port draws and points at it (plan #218): topic cards
   on the left rail beside one panel with the shown page
   (port_option_catalog.hpp), on desktop and touch alike. The menu's focused
   item says where the player is: on a topic, whose page the panel previews,
   or on a row of the page. The pad and keyboard walk each by the retail
   focus chain; a link or Back moves the focus between them. */
namespace x2::native {

/* The command of the focused `row` on `menu`: +1 for select or right, -1 for
   left. */
void options_screen_choose(const CPU &cpu, std::uint32_t menu,
                           const PortOptionRow &row, int direction);

/* The same from another thread, for the control channel: done at the next draw
   of the screen. */
void options_screen_ask(const PortOptionRow &row, int direction);

/* A text item's draw on CMenuOptions: true for a row or a value, which draw
   nothing themselves; the title label's draw puts up the whole screen and
   returns false so the label draws too. */
bool options_screen_draw(const CPU &cpu, std::uint32_t self);
/* A text item's destructor: the art goes with the screen's title. */
void options_screen_destroy(const CPU &cpu, std::uint32_t self);
/* Whether `name` is a row of CMenuOptions, which the screen gives a target
   of its own while it is shown. */
bool options_screen_has_row(std::string_view menu_class, std::string_view name);

/* Where the last draw put a row or topic, and a volume row's bar. */
struct OptionsScreenRow {
  input::SceneBox box;
  std::optional<input::SceneBox> bar;
};
std::optional<OptionsScreenRow> options_screen_row(std::uint32_t item);

} // namespace x2::native

#endif

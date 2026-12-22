#ifndef X2_MAIN_MENU_ROW_HPP
#define X2_MAIN_MENU_ROW_HPP

#include "x86rt.h"
#include "xmlb_tree.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

/* The main menu's seventh row, for Continue or Join beside the six retail
   rows. The derived ui/menus/main adds its item after the sixth in the pad's
   chain; the menu's scene has no place for it, so its card and text are drawn
   one pitch under the sixth when that row's label draws, and a pointer on it
   is taken here. Its text and command are the main menu's
   (continue_runtime.cpp). */
namespace x2::native {

inline constexpr std::string_view kMainMenuSeventhLabel = "label_option10";

/* `retail` with the seventh row; nothing when it is not the main menu this
   expects. */
std::optional<xmlb::Node> derive_main_menu(const xmlb::Node &retail,
                                           std::string *why);

/* A text item's draw on CMenuMain: true for the seventh row, which draws
   nothing itself; the sixth's draw puts up the seventh and returns false so
   the sixth draws too. */
bool main_menu_row_draw(const CPU &cpu, std::uint32_t self);
/* A text item's destructor: the row's art goes with its item. */
void main_menu_row_destroy(const CPU &cpu, std::uint32_t self);

} // namespace x2::native

#endif

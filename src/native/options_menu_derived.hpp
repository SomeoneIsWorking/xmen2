#ifndef X2_OPTIONS_MENU_DERIVED_HPP
#define X2_OPTIONS_MENU_DERIVED_HPP

#include <optional>
#include <string>

#include "xmlb_tree.hpp"

/* Options (plan #218), made from the retail Options menu and served by
   derived_menus.hpp in place of the install's file. */
namespace x2::native {

/* `retail` reduced to its rails, title and footer, holding every row of
   every page, each page's in one focus chain of its own: a game setting's
   label and value items, a port row's text item running the row's step
   commands. The screen (options_screen.hpp) shows one page at a time.
   Nothing when `retail` is not the Options menu this expects. */
std::optional<xmlb::Node> derive_options_menu(const xmlb::Node &retail,
                                              std::string *why);

/* Options' package with the art the screen draws added. */
std::optional<xmlb::Node> derive_options_package(const xmlb::Node &retail,
                                                 std::string *why);

} // namespace x2::native

#endif

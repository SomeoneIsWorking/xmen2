#ifndef X2_DERIVED_MENUS_HPP
#define X2_DERIVED_MENUS_HPP

#include "xmlb_tree.hpp"

#include <optional>
#include <string>

/* Retail menu files the port adds rows to, and the port's own pages made
   from one. Each is derived from the player's own install into the save
   directory on first open and served in its place, so every platform gets the
   same rows. The lists that name the game's heroes are derived the same way for
   the mods that add one, and every other file a mod brings is served as it is
   (mod_session.hpp). A file that cannot be derived opens as shipped and the
   failure is logged. */
namespace x2::native {

/* The host path to open for `guest_path` instead of the install's file, or
   null when neither the port nor a mod has another. */
const char *derived_menu_replacement(const char *guest_path);

} // namespace x2::native

#endif

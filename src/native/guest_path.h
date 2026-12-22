/* guest_path.h -- which file a Windows path of the guest names, as text.

   The guest is a 2005 network game: a peer may have taken it over, so no path
   it can spell may name a file outside its own folders. */
#pragma once

#include <string>
#include <string_view>

namespace x2::native {

enum class GuestRoot {
  Refused, /* no file of the game's */
  Install, /* the player's installed game, which the game only reads */
  Saves,   /* the game's own folder on the save drive */
};

struct GuestPath {
  GuestRoot root = GuestRoot::Refused;
  /* '/'-separated under that root, no "." or ".." left in it; "" is the root
     itself. */
  std::string relative;
};

/* The save drive holds the port's settings, identity and logs too; only what
   is under this folder is the game's. */
inline constexpr std::string_view kGuestSaveFolder = "Activision";

/* Drive S: is the save drive. Every other drive, a leading separator and a
   relative name are the install, as `win_path` says. ".." stops at the root,
   as it does on a drive. Refused: a component Windows would not open as a file
   of that folder (a device, a stream, one of only dots and spaces), and
   anything on the save drive outside the game's folder. */
GuestPath guest_path_of(std::string_view input);

/* A drive alone, "S:" or "C:\\": there, and never the game's to make. */
bool guest_path_is_drive(std::string_view path);

/* Whether `relative` is `folder` or something in it, whatever its case. Never
   for the empty folder. */
bool guest_path_within(std::string_view relative, std::string_view folder);

} // namespace x2::native

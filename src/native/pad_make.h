/* Whose marks a controller has. */
#pragma once

#include <cstdint>

namespace x2::native {

/* In the order of tools/pad_glyph_manifest.py's MAKES. A controller of no make
   known here has the Xbox marks: its buttons sit where they say. */
enum class PadMake : std::uint8_t {
  Xbox,
  PlayStation,
  Nintendo,
  SteamDeck
};

} // namespace x2::native

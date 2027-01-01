/* input.button_art: who drew the pictures of buttons and keys. */
#pragma once

#include <cstdint>

namespace x2::config {

/* In the order of tools/pad_glyph_manifest.py's ARTS: Kenney's Input Prompts,
   and the outlined ones made for the ports. */
enum class ButtonArt : std::uint8_t { Kenney, Outlined };
inline constexpr unsigned kButtonArts = 2u;

} // namespace x2::config

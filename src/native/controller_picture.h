/* The controller of Options' Buttons page: one glyph of the text path whose
   art is a whole picture (tools/render_prompt_glyphs.py), with one button lit
   on it. */
#pragma once

#include "prompt_glyph_quads.h"

#include <cstdint>

namespace x2::native {

/* The glyph code of the button lit from now on, 0 for none. */
void controller_picture_light(std::uint8_t glyph);

inline constexpr unsigned kControllerPictureQuads = 6u;

/* How many quads the picture takes as it is now. */
unsigned controller_picture_quad_count();

/* The picture across the width of the glyph's square cell `corners`, in the
   middle of its height, the lit button over it, and the four face buttons of
   the make in hand (button_look.h) where they are not the Xbox ones the
   picture has. */
unsigned controller_picture_quads(const float corners[4], std::uint32_t color,
                                  PromptQuad out[kControllerPictureQuads]);

} // namespace x2::native

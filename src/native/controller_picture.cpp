#include "controller_picture.h"

#include "button_look.h"
#include "pad_glyph_codes.h"
#include "prompt_glyph_atlas.h"

namespace x2::native {
namespace {

/* The lit button's place in the piece table; 0, the picture itself, for none. */
unsigned g_lit;

unsigned make() { return static_cast<unsigned>(button_look_make()); }

PromptQuad quad(unsigned index, const float corners[4], std::uint32_t color) {
  const x2_picture_piece &piece = x2_picture_pieces[make()][index];
  const float wide = corners[2] - corners[0];
  const float cell = corners[3] - corners[1];
  const float tall = X2_PICTURE_ASPECT * cell;
  const float top = corners[1] + 0.5F * (cell - tall);
  PromptQuad out{};
  out.x0 = corners[0] + piece.left * wide;
  out.y0 = top + piece.top * tall;
  out.x1 = corners[0] + piece.right * wide;
  out.y1 = top + piece.bottom * tall;
  out.u0 = piece.u0;
  out.v0 = piece.v0;
  out.u1 = piece.u1;
  out.v1 = piece.v1;
  out.color = color;
  out.codepoint = piece.code;
  out.sheet = X2_PICTURE_SHEET;
  out.face = static_cast<std::uint8_t>(make());
  return out;
}

} // namespace

void controller_picture_light(std::uint8_t glyph) {
  g_lit = 0u;
  for (unsigned i = 1u; i < X2_PICTURE_PIECES; ++i) {
    if (x2_picture_pieces[0][i].code == glyph) {
      g_lit = i;
    }
  }
}

unsigned controller_picture_quad_count() { return g_lit != 0u ? 2u : 1u; }

unsigned controller_picture_quads(const float corners[4], std::uint32_t color,
                                  PromptQuad out[kControllerPictureQuads]) {
  out[0] = quad(0u, corners, color);
  if (g_lit != 0u) {
    out[1] = quad(g_lit, corners, color);
  }
  return controller_picture_quad_count();
}

} // namespace x2::native

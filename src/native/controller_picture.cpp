#include "controller_picture.h"

#include "pad_glyph_codes.h"
#include "prompt_glyph_atlas.h"

namespace x2::native {
namespace {

const x2_picture_piece *g_lit;

PromptQuad quad(const x2_picture_piece &piece, const float corners[4],
                std::uint32_t color) {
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
  return out;
}

} // namespace

void controller_picture_light(std::uint8_t glyph) {
  g_lit = nullptr;
  for (unsigned i = 1u; i < X2_PICTURE_PIECES; ++i) {
    if (x2_picture_pieces[i].code == glyph) {
      g_lit = &x2_picture_pieces[i];
    }
  }
}

unsigned controller_picture_quad_count() { return g_lit != nullptr ? 2u : 1u; }

unsigned controller_picture_quads(const float corners[4], std::uint32_t color,
                                  PromptQuad out[kControllerPictureQuads]) {
  out[0] = quad(x2_picture_pieces[0], corners, color);
  if (g_lit != nullptr) {
    out[1] = quad(*g_lit, corners, color);
  }
  return controller_picture_quad_count();
}

} // namespace x2::native

#include "controller_picture.h"

#include "button_look.h"
#include "keycap_run.h"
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

/* How wide a button's picture is on the controller's, as a share of it: its
   disc fills three quarters of its cell and covers the button drawn there. */
constexpr float kFaceShare = 0.096F;

/* The picture has the Xbox face buttons itself. */
constexpr unsigned kFaces = 4u;
/* A face button that is not the lit one, beside it. */
constexpr std::uint32_t kUnlit = 0x707070u;
bool own_faces() { return button_look_make() != PadMake::Xbox; }

/* The picture of `face` in place of the button the controller's shows. */
PromptQuad face_quad(const x2_picture_piece &face,
                     const x2_button_picture &art, const float corners[4],
                     std::uint32_t color) {
  PromptQuad out = quad(face, corners, color);
  const float x = 0.5F * (out.x0 + out.x1);
  const float y = 0.5F * (out.y0 + out.y1);
  const float half_wide = 0.5F * kFaceShare * (corners[2] - corners[0]);
  const float half_tall = 0.5F * kFaceShare * (corners[3] - corners[1]);
  out.x0 = x - half_wide;
  out.x1 = x + half_wide;
  out.y0 = y - half_tall;
  out.y1 = y + half_tall;
  out.u0 = art.u0;
  out.v0 = art.v0;
  out.u1 = art.u1;
  out.v1 = art.v1;
  out.sheet = X2_KEYCAP_SHEET_ATLAS;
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

unsigned controller_picture_quad_count() {
  return 1u + (g_lit != nullptr ? 1u : 0u) + (own_faces() ? kFaces : 0u);
}

unsigned controller_picture_quads(const float corners[4], std::uint32_t color,
                                  PromptQuad out[kControllerPictureQuads]) {
  unsigned count = 0;
  out[count++] = quad(x2_picture_pieces[0], corners, color);
  if (g_lit != nullptr) {
    out[count++] = quad(*g_lit, corners, color);
  }
  if (!own_faces()) {
    return count;
  }
  for (unsigned i = 1u; i < X2_PICTURE_PIECES; ++i) {
    const x2_picture_piece &piece = x2_picture_pieces[i];
    if (piece.code < X2_PAD_GLYPH_FACE_A || piece.code > X2_PAD_GLYPH_FACE_Y) {
      continue;
    }
    if (const x2_button_picture *art = button_picture(piece.code)) {
      out[count++] = face_quad(
          piece, *art, corners, &piece == g_lit ? color : inked(color, kUnlit));
    }
  }
  return count;
}

} // namespace x2::native

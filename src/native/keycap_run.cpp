#include "keycap_run.h"

#include "button_look.h"
#include "pad_glyph_codes.h"
#include "prompt_glyph_atlas.h"
#include "prompt_glyph_quads.h"

#include <math.h>

namespace x2::native {

/* The cap's height in design pixels, and the lettering margin either side
   of a fitted label, in the same units. */
#define CAP_DESIGN_HEIGHT ((float)X2_PROMPT_SOURCE_CELL_DESIGN)
#define LABEL_MARGIN_DESIGN                                                    \
  ((float)X2_KEYCAP_LABEL_MARGIN * CAP_DESIGN_HEIGHT /                         \
   (float)X2_KEYCAP_CAP_UNITS)

static int name_char(uint16_t c) { return c > 0x20u && c < 0x7fu; }

unsigned keycap_run_length(const uint16_t *wide, unsigned length, unsigned at) {
  unsigned end;

  if (!wide || at >= length || wide[at] != X2_KEYCAP_GLYPH_LEFT) {
    return 0;
  }
  for (end = at + 1u; end < length && name_char(wide[end]); end++) {
  }
  if (end == at + 1u || end - at - 1u > kKeycapNameMax || end == length ||
      wide[end] != X2_KEYCAP_GLYPH_RIGHT) {
    return 0;
  }
  return end - at + 1u;
}

static struct x2::native::PromptQuad art_quad(const struct x2_keycap_art *art,
                                              float x0, float x1, float y0,
                                              float y1, uint32_t color) {
  struct x2::native::PromptQuad q;
  q.x0 = x0;
  q.y0 = y0;
  q.x1 = x1;
  q.y1 = y1;
  q.u0 = art->u0;
  q.v0 = art->v0;
  q.u1 = art->u1;
  q.v1 = art->v1;
  q.color = color;
  q.codepoint = X2_KEYCAP_GLYPH_LEFT;
  q.sheet = art->sheet;
  return q;
}

/* The text's colour, a D3DCOLOR, in the letters' own: it fades with the text
   and darkens with it. */
static uint32_t inked(uint32_t color, uint32_t ink) {
  uint32_t out = color & 0xff000000u;
  for (unsigned shift = 0; shift < 24u; shift += 8u) {
    out |= (((color >> shift) & 0xffu) * ((ink >> shift) & 0xffu) / 255u)
           << shift;
  }
  return out;
}

void keycap_quads(const float left[4], const float right[4],
                  const struct x2_keycap_art *label, uint32_t color,
                  struct x2::native::PromptQuad out[kKeycapQuads]) {
  const float x0 = left[0], x1 = right[2], y0 = left[1], y1 = left[3];
  const float dir = x1 >= x0 ? 1.0f : -1.0f;
  const float span = fabsf(x1 - x0);
  const float unit = fabsf(y1 - y0) / CAP_DESIGN_HEIGHT;
  const float fit = fmaxf(span - 2.0f * LABEL_MARGIN_DESIGN * unit, 0.0f);
  const float text = fminf(label->design_w * unit, fit);
  const float centre = 0.5f * (x0 + x1);
  const auto frame = keycap_frame();
  float edge = frame[X2_KEYCAP_FRAME_LEFT].design_w * unit;

  if (2.0f * edge > span) {
    edge = 0.5f * span;
  }
  out[0] = art_quad(&frame[X2_KEYCAP_FRAME_LEFT], x0, x0 + dir * edge, y0, y1,
                    color);
  out[1] = art_quad(&frame[X2_KEYCAP_FRAME_MIDDLE], x0 + dir * edge,
                    x1 - dir * edge, y0, y1, color);
  out[2] = art_quad(&frame[X2_KEYCAP_FRAME_RIGHT], x1 - dir * edge, x1, y0, y1,
                    color);
  out[3] =
      art_quad(label, centre - dir * 0.5f * text, centre + dir * 0.5f * text,
               y0, y1, inked(color, keycap_ink()));
}

struct x2::native::PromptQuad key_picture_quad(const float first[4],
                                               const float last[4], int picture,
                                               uint32_t color) {
  const x2_button_picture &art = key_picture_art(picture);
  const x2_keycap_art square = {art.u0, art.v0, art.u1,
                                art.v1, 0.0f,   X2_KEYCAP_SHEET_ATLAS};
  const float centre = 0.5f * (first[0] + last[2]);
  const float half =
      0.5f * fabsf(first[3] - first[1]) * (last[2] >= first[0] ? 1.0f : -1.0f);
  return art_quad(&square, centre - half, centre + half, first[1], first[3],
                  color);
}

} // namespace x2::native

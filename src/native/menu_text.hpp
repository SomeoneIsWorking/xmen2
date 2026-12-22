#ifndef X2_MENU_TEXT_HPP
#define X2_MENU_TEXT_HPP

#include "../input/touch_cards.hpp"
#include "guest_call.hpp"

#include <cstdint>
#include <string_view>
#include <utility>

/* Text drawn by port code with a menu item's own text box and font, as the
   game's items draw theirs (external/xmen2-decomp/docs/notes/menus.md). */
namespace x2::native::menu_text {

/* Guest bytes a line is fitted into. */
inline constexpr std::uint32_t kLineBytes = 0x200u;
/* The text box line's alignment: 1 centred, 2 right; 8 centres it in h. */
inline constexpr std::uint32_t kAlignCentre = 0x1u;
inline constexpr std::uint32_t kAlignRight = 0x2u;
inline constexpr std::uint32_t kAlignMiddle = 0x8u;

/* The height of a line of `box`'s font at scale 1. */
float line_height(guest::GuestCall &call, std::uint32_t box);

/* `text` copied to `out` (kLineBytes), and its widest line in `box`'s
   font. */
float width(guest::GuestCall &call, std::uint32_t box, std::uint32_t out,
            std::string_view text, float scale);
/* The guest string at `text` broken in place by the font's wrap at `width`
   and `scale`; its height in the scene. */
float wrap_in_place(guest::GuestCall &call, std::uint32_t box,
                    std::uint32_t text, float width, float scale);

/* `text` copied to `out` (kLineBytes) and broken by the font's wrap at
   `width`; true when it stayed on one line no wider than `width`. The wrap
   breaks only at a space, so a long word stays on one line too wide. */
bool wrap(guest::GuestCall &call, std::uint32_t box, std::uint32_t out,
          std::string_view text, float width, float scale);
/* The first break in `out` replaced with "...". */
void cut_with_ellipsis(std::uint32_t out);
/* English cuts a long line with "..."; other languages are not cut. */
bool is_english(guest::GuestCall &call);

/* Text shrinks to fit down to this share of its size, found in this many
   halvings. */
inline constexpr float kSmallestText = 0.6F;
inline constexpr int kFitSteps = 6;

/* The largest scale from `high` down to kSmallestText of it at which
   `fits(scale)` holds; the smallest when none does. */
template <typename Fits> float fitted_scale(float high, Fits &&fits) {
  float low = kSmallestText * high;
  if (fits(high)) {
    return high;
  }
  if (!fits(low)) {
    return low;
  }
  for (int step = 0; step < kFitSteps; ++step) {
    const float middle = 0.5F * (low + high);
    (fits(middle) ? low : high) = middle;
  }
  return low;
}

/* The one size every row, title and footer a menu draws is at: its own
   font record at scale 1, as retail draws the main menu's rows (they all use
   the "medium" record), shrunk only as far as `fits` needs. */
template <typename Fits> float row_scale(Fits &&fits) {
  return fitted_scale(1.0F, std::forward<Fits>(fits));
}

/* The text box line (FUN_005eecf0) over `area` in the scene: `item` is the
   item whose box the text box belongs to, `align` its flags. */
void line(guest::GuestCall &call, std::uint32_t item, std::uint32_t box,
          const input::SceneBox &area, float scale, std::uint32_t align,
          std::uint32_t colour, std::uint32_t text);

/* `text` on one line of `area` through `host`'s text box at `scale`, shrunk
   as far as it needs to fit and cut there if that is not enough. */
void fitted_line(guest::GuestCall &call, std::uint32_t host,
                 const input::SceneBox &area, std::string_view text,
                 float scale, std::uint32_t align, std::uint32_t colour);

/* A card's label at its left and value at its right, through `host`'s text
   box in `self`'s style lit when `focused`, both at the one scale that fits
   them; text inset `pad` card heights from its ends, the label given
   `label_share` of the width. */
void label_and_value(guest::GuestCall &call, std::uint32_t host,
                     std::uint32_t self, const input::SceneBox &card,
                     std::string_view label, std::string_view value,
                     bool focused, float pad, float label_share);

} // namespace x2::native::menu_text

#endif

#ifndef X2_POPUP_ROW_SPACING_HPP
#define X2_POPUP_ROW_SPACING_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

/* The room between the entries of a question box on a mouse, keyboard or
   controller. The game sets them line on line, and its bar over the lit one
   covers part of the next. Scene units, z up. */
namespace x2::input {

/* Of a line's height, when the box has the room. */
inline constexpr float kPopupRowGap = 1.0F;

struct PopupRows {
  /* The top of the text, and the lowest its last line may reach. */
  float top = 0.0F;
  float bottom = 0.0F;
  float line = 0.0F;
  /* The page's own text above the entries. */
  float title = 0.0F;
  /* That text as the game's pointer has it, which cuts each height it adds up
     to a whole number. */
  float retail_title = 0.0F;
  /* Each shown entry's height as the game sets it. */
  std::vector<float> rows;

  float gap() const {
    if (rows.size() < 2u) {
      return 0.0F;
    }
    float used = title;
    for (const float row : rows) {
      used += row;
    }
    const float each =
        (top - bottom - used) / static_cast<float>(rows.size() - 1u);
    return std::clamp(each, 0.0F, kPopupRowGap * line);
  }

  /* `z` where the game, which knows no gap, looks for what is drawn there. */
  float retail_z(float z) const {
    const float space = gap();
    float drawn = top - title;
    float retail = top - retail_title;
    for (const float row : rows) {
      if (std::abs(z - drawn) <= 0.5F * (row + space)) {
        return retail;
      }
      drawn -= row + space;
      retail -= std::trunc(row);
    }
    return z;
  }
};

} // namespace x2::input

#endif

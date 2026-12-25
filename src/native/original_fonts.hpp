/* Whether a font's letters are the ones the 2005 game shipped. A translation
 * or font mod draws its own letters into the font's texture, under the same
 * character codes, so only the original ones may be redrawn from the port's
 * typefaces. */
#pragma once

namespace x2::native {

/* `name` as the font list has it, such as "X2F_med_HD". False for a changed,
   missing or unknown texture. */
bool original_font_letters(const char *name);

} // namespace x2::native

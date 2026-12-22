#ifndef X2_PAD_PICTURE_LAYOUT_HPP
#define X2_PAD_PICTURE_LAYOUT_HPP

#include "touch_cards.hpp"

#include <cstdint>
#include <vector>

/* A controller drawn from the shared set's body with its buttons' prompt
   glyphs where they sit on it, so the button of an action can be pointed
   at. */
namespace x2::input {

/* The d-pad with no direction asked for, which no physical code is. */
inline constexpr std::uint32_t kPadPictureDpad = 0u;

struct PadPicturePart {
  /* The code (pad_binding_rows.hpp) whose glyph is drawn here, or
     kPadPictureDpad. */
  std::uint32_t code;
  SceneBox box;
  /* The action's own button. */
  bool lit;
};

/* The picture's height over its width. */
inline constexpr float kPadPictureAspect = 60.0F / 72.0F;

/* Where the body's square cell goes for its picture to fill `area`, which has
   that aspect. */
SceneBox pad_picture_body(const SceneBox &area);

/* The pad's parts inside `area`, the one that holds `lit` (0 for none) lit;
   a stick or the d-pad shows the direction asked for. */
std::vector<PadPicturePart> layout_pad_picture(const SceneBox &area,
                                               std::uint32_t lit);

} // namespace x2::input

#endif

#include "button_look.h"

#include "pad_glyph_codes.h"
#include "prompt_glyph_atlas.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace x2::native {

namespace {

using x2::config::ButtonArt;

static_assert(X2_BUTTON_ARTS == x2::config::kButtonArts);
static_assert(X2_BUTTON_MAKES == static_cast<unsigned>(PadMake::SteamDeck) + 1u);

ButtonArt g_art = ButtonArt::Kenney;
PadMake g_make = PadMake::Xbox;

} // namespace

void button_look_set_art(ButtonArt art) { g_art = art; }
void button_look_set_make(PadMake make) { g_make = make; }
PadMake button_look_make() { return g_make; }

ButtonMakeScope::ButtonMakeScope(PadMake make)
    : before_(std::exchange(g_make, make)) {}
ButtonMakeScope::~ButtonMakeScope() { g_make = before_; }

const x2_button_picture *button_picture(std::uint16_t codepoint) {
  /* Bytes of the run belong to the game's fonts, so the icons are not one
     after the other: their order is counted through the published ones. */
  if (codepoint < X2_PAD_GLYPH_FIRST || codepoint > X2_PAD_GLYPH_LAST ||
      !x2_prompt_cells[codepoint - X2_PROMPT_GLYPH_FIRST].published) {
    return nullptr;
  }
  const auto icon = static_cast<unsigned>(std::count_if(
      x2_prompt_cells, x2_prompt_cells + (codepoint - X2_PROMPT_GLYPH_FIRST),
      [](const x2_prompt_cell &c) { return c.published != 0; }));
  return icon < X2_BUTTON_ICONS
             ? &x2_button_pictures[static_cast<unsigned>(g_art)]
                                  [static_cast<unsigned>(g_make)][icon]
             : nullptr;
}

std::span<const x2_keycap_art, 3> keycap_frame() {
  static_assert(X2_KEYCAP_FRAME_COUNT == 3);
  return std::span<const x2_keycap_art, 3>(
      x2_keycap_frames[static_cast<unsigned>(g_art)]);
}

std::uint32_t keycap_ink() {
  static constexpr std::uint32_t kInks[X2_BUTTON_ARTS] = X2_KEYCAP_INKS;
  return kInks[static_cast<unsigned>(g_art)];
}

int key_picture(const char *name, std::uint32_t key) {
  if (g_art != ButtonArt::Kenney || name == nullptr || name[0] == '\0') {
    return -1;
  }
  const char typed = name[1] == '\0' ? name[0] : '\0';
  const auto found = std::find_if(
      std::begin(x2_key_pictures), std::end(x2_key_pictures),
      [typed, key](const x2_key_picture &p) {
        return typed != '\0' ? p.name == typed : p.key != 0u && p.key == key;
      });
  return found == std::end(x2_key_pictures)
             ? -1
             : static_cast<int>(found - std::begin(x2_key_pictures));
}

void key_picture_text(int picture, char out[kKeyPictureText]) {
  out[0] = static_cast<char>(X2_KEYCAP_GLYPH_PICTURE);
  out[1] = static_cast<char>('0' + picture / 10);
  out[2] = static_cast<char>('0' + picture % 10);
  out[3] = '\0';
}

int key_picture_at(const std::uint16_t *wide, unsigned length, unsigned at) {
  const auto digit = [&](unsigned i) {
    return i < length && wide[i] >= '0' && wide[i] <= '9' ? wide[i] - '0' : -1;
  };
  if (at >= length || wide[at] != X2_KEYCAP_GLYPH_PICTURE ||
      digit(at + 1u) < 0 || digit(at + 2u) < 0) {
    return -1;
  }
  const int picture = 10 * digit(at + 1u) + digit(at + 2u);
  return picture < static_cast<int>(X2_KEY_PICTURES) ? picture : -1;
}

const x2_button_picture &key_picture_art(int picture) {
  return x2_key_pictures[picture].picture;
}

} // namespace x2::native

/* Which of the atlas's looks the prompts have: whose pictures, and for which
   make of controller. */
#pragma once

#include "button_art.h"
#include "pad_make.h"

#include <cstddef>
#include <cstdint>
#include <span>

struct x2_button_picture;
struct x2_keycap_art;

namespace x2::native {

/* The setting, told at the start of every frame. */
void button_look_set_art(x2::config::ButtonArt art);
/* The make of the controller in hand. */
void button_look_set_make(PadMake make);
PadMake button_look_make();
/* Buttons drawn while it lives are of `make`, which need not be in hand. */
class ButtonMakeScope {
public:
  explicit ButtonMakeScope(PadMake make);
  ~ButtonMakeScope();
  ButtonMakeScope(const ButtonMakeScope &) = delete;
  ButtonMakeScope &operator=(const ButtonMakeScope &) = delete;

private:
  PadMake before_;
};

/* The picture of a pad codepoint, or null for a codepoint that has none. */
const x2_button_picture *button_picture(std::uint16_t codepoint);

/* The three slices of the cap a key is lettered on, and its letters' RGB. */
std::span<const x2_keycap_art, 3> keycap_frame();
std::uint32_t keycap_ink();

/* Which whole key shows the key `name`, whose DirectInput code is `key`; -1
   where it is to be lettered. A key that types a character goes by its name,
   which the keyboard's layout decides, any other by its code. */
int key_picture(const char *name, std::uint32_t key);
/* That key as text: the picture's codepoint and two digits, with the ending
   zero. */
inline constexpr std::size_t kKeyPictureText = 4u;
void key_picture_text(int picture, char out[kKeyPictureText]);
/* The key whose text starts at wide[at], or -1. */
int key_picture_at(const std::uint16_t *wide, unsigned length, unsigned at);
const x2_button_picture &key_picture_art(int picture);

} // namespace x2::native

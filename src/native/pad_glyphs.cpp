#include "../config/environment.h"
#include "x2_log.h"
/* Prompt pictures at the game's own physical-input naming boundary.
 *
 * XMen2.exe FUN_00619e30 selects an action binding and asks FUN_006281f0 to
 * name its (device kind, physical code), then formats that name as "[%s]".
 * The original name function's measured pad vocabulary is:
 *
 *   kinds 3..0xc       gamepad slots 0..9
 *   codes 0x15..0x31  "Btn N" (the active DirectInput order is in
 *                       dinput_pad.cpp)
 *   codes 1..0x10     signed axes: X+ X- Y+ Y- (1..4, left stick),
 *                       Z+ (5) / Z- (6) are LT / RT, RX+ RX- RY+ RY-
 *                       (7..10, right stick)
 *   codes 0x11..0x14  POV directions -- X+ X- Y+ Y-, i.e. right, left,
 *                       down, up, and each gets its OWN glyph
 *
 * This port replaces a pad's names while its own prompts are on, with the
 * marks of that pad's make (button_look.h), and those of the keys that are
 * whole pictures. Every other name stays the original's: the other keys are
 * lettered with it (prompt_labels.cpp).
 *
 * WHICH BINDING THE LABEL DESCRIBES is the other half, and without it the
 * naming override above can be perfectly correct and never fire on screen.
 * FUN_00619e30 asks FUN_006294b0 for slots 2, 0, 1, 1 in that order and takes
 * the first with a non-zero device kind. Slot 2 of the set it reads is where
 * FUN_0061b030 puts its own hardcoded menu keys -- row 4 slot 2 is DIK Return
 * -- so the keyboard always wins and a dialog reads "[ENTER]" with a pad in
 * hand. So a second override sits on FUN_006294b0: while the assigned pad is
 * the player's active source, a row that HAS its binding
 * is named by it whatever slot it sits in; keyboard-active hotswap super-calls.
 *
 * That is a deliberate change of behaviour rather than a faithful one, and it
 * is the behaviour the feature is for: a prompt names the last device used by
 * that player. It is confined to the label -- FUN_006294b0 has four call sites
 * and all four are inside FUN_00619e30 -- so no input path is affected, and
 * with no active assigned pad the original order is untouched.
 */
#include "pad_glyphs.h"

#include "button_look.h"
#include "dinput8_controller_slots.h"
#include "dinput_pad.h"
#include "guest_modules.h"
#include "pad_glyph_codes.h"
#include "player_input.h"
#include "prompt_glyphs.h"
#include "prompt_labels.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <stdio.h>
#include <stdlib.h>

#define NAME_BUFFER_RVA 0x0066aec8u /* original static at 0x00a6aec8 */

#include "guest_body.h"
#include "input_bindings.h"

static unsigned long g_mapped, g_deferred, g_keys;
static unsigned long g_rows_asked, g_rows_padded, g_rows_no_pad;

/*
 * X2_PAD_GLYPH_PROBE=<char> -- draw this ASCII character instead of the glyph
 * byte, everywhere the glyph would have gone.
 *
 * The delivery path and the RENDERING of the byte it delivers are two
 * different questions, and the on-screen symptom of a failure is the same for
 * both: "[]", an empty pair of brackets. With this set to a character the
 * stock font certainly has, a prompt that reads "[#] Back" proves the label is
 * built, routed and drawn, and narrows the fault to the codepoint; a prompt
 * that still reads "[]" proves it never gets that far. Off unless asked for.
 */
static int probe_char(void) {
  static int c = -1;
  if (c < 0) {
    const char *e =
        config_override_get(x2::config::ConfigOverride::PadGlyphProbe);
    /* "0xNN" forces a raw byte -- use it to put an ASYMMETRIC glyph on
       every prompt (LB and RB carry an L and an R), which is the only way
       to tell a mirrored atlas cell from an upright one. A bare character
       forces that character. */
    if (e && e[0] == '0' && (e[1] == 'x' || e[1] == 'X'))
      c = (int)strtol(e + 2, NULL, 16) & 0xff;
    else
      c = (e && *e) ? (unsigned char)*e : 0;
    if (c)
      x2_log_error("PAD-GLYPHS: X2_PAD_GLYPH_PROBE -- every pad "
                   "prompt will draw byte 0x%02x ('%c') instead of "
                   "its glyph. This is a diagnostic; unset it to see "
                   "the real art.\n",
                   c, c >= 0x20 && c < 0x7f ? c : '.');
  }
  return c;
}

namespace x2::native {

uint8_t pad_glyph_code(uint32_t code) {
  static const uint8_t buttons[] = {X2_PAD_GLYPH_FACE_A, X2_PAD_GLYPH_FACE_B,
                                    X2_PAD_GLYPH_FACE_X, X2_PAD_GLYPH_FACE_Y,
                                    X2_PAD_GLYPH_LB,     X2_PAD_GLYPH_RB,
                                    X2_PAD_GLYPH_BACK,   X2_PAD_GLYPH_START};
  /* The POV hat, ONE GLYPH PER DIRECTION. A single d-pad picture for all
     four is what the game asks about four different bindings, and a prompt
     offering four d-pad choices then draws the same icon four times -- less
     than the keyboard text it replaced, which at least said UP or LEFT
     (#88). The code order is DirectInput's POV pairs: X+ X- Y+ Y-, and Y+
     is DOWN here exactly as it is on the sticks. */
  static const uint8_t pov[] = {X2_PAD_GLYPH_DPAD_RIGHT, X2_PAD_GLYPH_DPAD_LEFT,
                                X2_PAD_GLYPH_DPAD_DOWN, X2_PAD_GLYPH_DPAD_UP};
  if (code >= 0x15u && code < 0x15u + sizeof buttons)
    return buttons[code - 0x15u];
  if (code == 0x1fu)
    return X2_PAD_GLYPH_LT;
  if (code == 0x20u)
    return X2_PAD_GLYPH_RT;
  /* The sticks, one glyph per DIRECTION, in DirectInput's signed-axis order:
     X+ X- Y+ Y- for the left stick at 1..4 and for the right at 7..10, Y+
     being down. Menu footers bind them ("Scroll", "Rotate"), and a name
     like "Axis LY-" in a keycap is no picture of a pad (#184). */
  static const uint8_t left_stick[] = {
      X2_PAD_GLYPH_LS_RIGHT, X2_PAD_GLYPH_LS_LEFT, X2_PAD_GLYPH_LS_DOWN,
      X2_PAD_GLYPH_LS_UP};
  static const uint8_t right_stick[] = {
      X2_PAD_GLYPH_RS_RIGHT, X2_PAD_GLYPH_RS_LEFT, X2_PAD_GLYPH_RS_DOWN,
      X2_PAD_GLYPH_RS_UP};
  if (code >= 0x11u && code < 0x11u + sizeof pov)
    return pov[code - 0x11u];
  if (code >= 1u && code < 1u + sizeof left_stick)
    return left_stick[code - 1u];
  if (code >= 7u && code < 7u + sizeof right_stick)
    return right_stick[code - 7u];
  if (code == 0x1du)
    return X2_PAD_GLYPH_LS;
  if (code == 0x1eu)
    return X2_PAD_GLYPH_RS;
  return 0;
}

} // namespace x2::native

/* Is this byte one of the codepoints this port publishes? The bounds are
   generated with the glyphs, because a hand-written range ending at whichever
   glyph is currently last stops covering the set the moment one is added. */
static uint32_t name_buffer(void) {
  uint32_t base = x2::native::guest_exe_base();
  return base ? base + NAME_BUFFER_RVA : 0;
}

static int host_pad_for_kind(uint32_t kind) {
  if (kind < 3u || kind > 0xcu)
    return -1;
  return x2::native::dinput8_controller_host_pad_for_slot((int)kind - 3);
}

#define KEYBOARD_KIND 1u

/* The original has just named key `code`: a key that is a whole picture is
   named by that instead. */
static void name_key_picture(CPU *C, uint32_t code) {
  char name[2] = {(char)RD8(C->reg[kX86pEax]), 0};
  char text[x2::native::kKeyPictureText];
  const uint32_t out = name_buffer();
  if (!out || !name[0])
    return;
  /* Longer names all count the same: such a key goes by its code. */
  const int picture = x2::native::key_picture(
      RD8(C->reg[kX86pEax] + 1u) ? "longer" : name, code);
  if (picture < 0 || !x2::native::prompt_glyphs_enabled() ||
      !x2::native::prompt_glyph_available(X2_KEYCAP_GLYPH_PICTURE))
    return;
  x2::native::key_picture_text(picture, text);
  for (unsigned i = 0; i < sizeof text; i++)
    WR8(out + i, (uint8_t)text[i]);
  C->reg[kX86pEax] = out;
  g_keys++;
}

void x2_override_006281f0(CPU *C) {
  uint32_t kind = RD32(C->reg[kX86pEsp] + 4u);
  uint32_t code = RD32(C->reg[kX86pEsp] + 8u);
  uint8_t glyph;
  uint32_t out;
  int host_pad;

  glyph = x2::native::pad_glyph_code(code);
  host_pad = host_pad_for_kind(kind);
  if (!x2::native::prompt_glyphs_enabled() || host_pad < 0 || !glyph ||
      !x2::native::prompt_glyph_available(glyph) || !(out = name_buffer())) {
    g_deferred++;
    x86_guest_body(C, "XMen2.exe", 0x006281f0u);
    if (kind == KEYBOARD_KIND && C->reg[kX86pEax])
      name_key_picture(C, code);
    return;
  }
  x2::native::button_look_set_make(dinput_pad_make(host_pad));

  /* The original returns one of its own static buffers. Reusing that guest
     buffer preserves the pointer lifetime and keeps the pointer 32-bit; a
     host string literal would truncate on this 64-bit process. */
  if (probe_char())
    glyph = (uint8_t)probe_char();
  WR8(out, glyph);
  WR8(out + 1u, 0);
  C->reg[kX86pEax] = out;
  C->reg[kX86pEsp] += 12u; /* RET 8: return address + the two stack arguments */
  g_mapped++;
}

/*
 * FUN_006294b0(row, slot, *kind, *code) -- the label's binding reader.
 *
 * __thiscall, RET 0x10, and it writes nothing when the caller passes a null
 * out-pointer, which the original checks for and so does this.
 */

static bool g_menu_set;

/* The row's pad binding, in whichever slot holds it. 0 if it has none. */
static int row_pad_binding(uint32_t object, uint32_t row, uint32_t *kind,
                           uint32_t *code) {
  uint32_t slot, k, c;
  int host_pad;
  for (slot = 0; slot < INPUT_BINDING_SLOTS; slot++) {
    if (!input_bindings_read(object, row, slot, &k, &c))
      continue;
    host_pad = host_pad_for_kind(k);
    if (host_pad < 0)
      continue;
    if (!x2::input::player_input_pad_is_active_source(host_pad))
      continue;
    *kind = k;
    *code = c;
    return 1;
  }
  return 0;
}

void x2_override_006294b0(CPU *C) {
  uint32_t object = C->reg[kX86pEcx];
  uint32_t row = RD32(C->reg[kX86pEsp] + 4u);
  uint32_t out_kind = RD32(C->reg[kX86pEsp] + 0xcu);
  uint32_t out_code = RD32(C->reg[kX86pEsp] + 0x10u);
  uint32_t kind, code;
  char why[128];

  if (g_menu_set) {
    const uint32_t menu =
        input_bindings_object_at(INPUT_SET_MENU, why, (int)sizeof why);
    object = menu ? menu : object;
  }
  g_rows_asked++;
  if (!x2::native::prompt_glyphs_enabled() ||
      row >= x2::input::INPUT_BINDING_ROWS ||
      !row_pad_binding(object, row, &kind, &code)) {
    g_rows_no_pad++;
    x86_guest_body(C, "XMen2.exe", 0x006294b0u);
    return;
  }
  if (out_kind)
    WR32(out_kind, kind);
  if (out_code)
    WR32(out_code, code);
  C->reg[kX86pEsp] += 4u + 0x10u; /* RET 0x10 */
  g_rows_padded++;
}

/* Register the prompt name and label-selection boundaries. */
__attribute__((constructor)) static void
x2_pad_glyphs_register_overrides(void) {
  x86_register_override("XMen2.exe", 0x006281f0, x2_override_006281f0);
  x86_register_override("XMen2.exe", 0x006294b0, x2_override_006294b0);
}

namespace x2::native {

void pad_glyphs_name_menu_set(bool menus) { g_menu_set = menus; }

void pad_glyphs_report(void) {
  static int done;
  if (done++)
    return;
  x2_log_info("  Prompt names: %lu pad picture(s), %lu whole key(s) among %lu "
              "original name(s); native prompt rendering %s\n",
              g_mapped, g_keys, g_deferred,
              x2::native::prompt_glyphs_enabled() ? "enabled" : "disabled");
  /* With the denominator, because "0 glyphs" means one thing when the label
     was never built at all and another when it was built 900 times and every
     row named the keyboard. */
  x2_log_info("  Prompt rows: %lu label read(s) -- %lu answered with the "
              "row's pad binding, %lu had none and used the game's own slot "
              "order\n",
              g_rows_asked, g_rows_padded, g_rows_no_pad);
  x2::native::prompt_labels_report();
}

} // namespace x2::native

/* Presentation for the action labels produced by XMen2.exe FUN_00619e30.
 *
 * The retail function returns "[NAME]". A pad name is already a complete
 * picture and loses the brackets, as does a key that is one (button_look.h).
 * Any other keyboard name becomes a keycap run
 * (keycap_run.h): layout-only edges around the retail name, over which the
 * drawer paints the whole key from shared art. A rebind changes the prompt
 * immediately, and the keyboard costs two codepoints. A name that cannot be
 * lettered (keycap_labels.h reports why) keeps the game's own "[NAME]": a key
 * drawn half in shared art and half in the game's font is the defect this
 * replaced.
 */
#include "prompt_labels.h"
#include "kept_state.h"
#include "pad_glyphs.h"
#include "retail_front_end.hpp"
#include "x2_log.h"

#include "button_look.h"
#include "guest_heap.h"
#include "keycap_labels.h"
#include "keycap_run.h"
#include "pad_glyph_codes.h"
#include "prompt_glyphs.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "guest_body.h"
#include <stdio.h>
#include <string.h>

namespace x2::native {

namespace {

#define LABEL_BUFFER_BYTES 512u
#define MAX_RETAIL_LABEL 127u

static unsigned long g_unchanged, g_pad_labels, g_keycap_labels;
static unsigned long g_buffer_failures;

static uint32_t g_styled_label;
X2_KEEP(g_styled_label);

} // namespace

uint32_t prompt_label_buffer() { return g_styled_label; }

namespace {

/* WHO asks for these labels? The composed label is handed back as a return
   value, and nothing in this file knows whether the caller draws it, stores
   it or throws it away -- which is exactly the gap that made "2,264 labels
   composed, 0 prompt codepoints at the glyph loop" (C267) unreadable: a
   label READ is not a label DRAWN. Recording the return address at entry
   names the consumer from a real run, the same way the getTexture probe
   named the glyph loop. Always on: it is a handful of compares against a
   tiny table, and a census nobody arms is a census nobody has. */
#define MAX_LABEL_SITES 16
static uint32_t g_sites[MAX_LABEL_SITES];
static unsigned long g_site_counts[MAX_LABEL_SITES];
static unsigned g_n_sites;
static unsigned long g_site_overflow;

static void note_caller(uint32_t ret) {
  unsigned i;
  for (i = 0; i < g_n_sites; i++)
    if (g_sites[i] == ret) {
      g_site_counts[i]++;
      return;
    }
  if (g_n_sites == MAX_LABEL_SITES) {
    g_site_overflow++;
    return;
  }
  g_sites[g_n_sites] = ret;
  g_site_counts[g_n_sites] = 1;
  g_n_sites++;
}

static int pad_glyph_byte(uint8_t value) {
  return value >= X2_PAD_GLYPH_FIRST && value <= X2_PAD_GLYPH_LAST;
}

static int keycap_glyphs_available(void) {
  return prompt_glyph_available(X2_KEYCAP_GLYPH_LEFT) &&
         prompt_glyph_available(X2_KEYCAP_GLYPH_RIGHT);
}

} // namespace

PromptLabelStyle prompt_label_rewrite(const uint8_t *input, uint8_t *output,
                                      size_t capacity) {
  size_t length, name_length, i;
  uint16_t run[x2::native::kKeycapNameMax + 2u] = {};

  if (!input || !output || !capacity)
    return PromptLabelStyle::Unchanged;
  length = strlen((const char *)input);
  if (length == 3u && input[0] == '[' && pad_glyph_byte(input[1]) &&
      input[2] == ']') {
    if (capacity < 2u || !prompt_glyph_available(input[1]))
      return PromptLabelStyle::Unchanged;
    output[0] = input[1];
    output[1] = 0;
    return PromptLabelStyle::PadGlyph;
  }
  if (length == kKeyPictureText + 1u && input[0] == '[' &&
      input[1] == X2_KEYCAP_GLYPH_PICTURE && input[length - 1u] == ']') {
    if (capacity < kKeyPictureText || !prompt_glyph_available(input[1]))
      return PromptLabelStyle::Unchanged;
    memcpy(output, input + 1u, length - 2u);
    output[length - 2u] = 0;
    return PromptLabelStyle::Keycap;
  }
  if (length < 3u || input[0] != '[' || input[length - 1u] != ']')
    return PromptLabelStyle::Unchanged;
  if (!keycap_glyphs_available())
    return PromptLabelStyle::Unchanged;
  name_length = length - 2u;
  if (name_length > x2::native::kKeycapNameMax ||
      (name_length == 3u && memcmp(input + 1u, "???", 3u) == 0))
    return PromptLabelStyle::Unchanged;
  run[0] = X2_KEYCAP_GLYPH_LEFT;
  for (i = 0; i < name_length; i++) {
    run[i + 1u] = input[i + 1u];
  }
  run[name_length + 1u] = X2_KEYCAP_GLYPH_RIGHT;
  /* Composed only as a run the drawer will take, and lettered now, so a key
     that cannot be drawn whole is never composed. */
  if (x2::native::keycap_run_length(run, (unsigned)name_length + 2u, 0u) !=
          name_length + 2u ||
      !x2::native::keycap_label_art(run + 1u, (unsigned)name_length))
    return PromptLabelStyle::Unchanged;
  if (name_length + 3u > capacity)
    return PromptLabelStyle::Unchanged;

  output[0] = X2_KEYCAP_GLYPH_LEFT;
  memcpy(output + 1u, input + 1u, name_length);
  output[name_length + 1u] = X2_KEYCAP_GLYPH_RIGHT;
  output[name_length + 2u] = 0;
  return PromptLabelStyle::Keycap;
}

/* $MENU_OK, BACK, NEXT, PREV and OTHER name what a button does in a menu.
   $MENU_ACCEPT and $MENU_SUBTRACT share their actions with Attack and Use, so
   those are a menu's only while one is up. */
static bool menu_action(const CPU &cpu, uint32_t action) {
  constexpr uint32_t kAccept = 4u, kSubtract = 8u, kOk = 0x14u, kOther = 0x18u;
  return (action >= kOk && action <= kOther) ||
         ((action == kAccept || action == kSubtract) &&
          x2::retail::FrontEnd::active_menu_object(cpu) != 0u);
}

void override_00619e30(CPU *C) {
  uint8_t retail[MAX_RETAIL_LABEL + 1u] = {};
  uint8_t styled[LABEL_BUFFER_BYTES];
  uint32_t out;
  size_t length;
  PromptLabelStyle style;

  /* Before the super-call: the retail body pops its own return address. */
  note_caller(RD32(C->reg[kX86pEsp]));
  pad_glyphs_name_menu_set(menu_action(*C, RD32(C->reg[kX86pEsp] + 4u)));
  x86_guest_body(C, "XMen2.exe", 0x00619e30u);
  pad_glyphs_name_menu_set(false);
  out = C->reg[kX86pEax];
  if (!out || !prompt_glyphs_enabled()) {
    g_unchanged++;
    return;
  }
  for (length = 0; length < MAX_RETAIL_LABEL; length++) {
    retail[length] = RD8(out + (uint32_t)length);
    if (!retail[length])
      break;
  }
  if (length == MAX_RETAIL_LABEL) {
    g_unchanged++;
    return;
  }
  style = prompt_label_rewrite(retail, styled, sizeof styled);
  if (style == PromptLabelStyle::Unchanged) {
    g_unchanged++;
    return;
  }
  if (!g_styled_label)
    g_styled_label = guest_malloc(LABEL_BUFFER_BYTES);
  if (!g_styled_label) {
    g_buffer_failures++;
    return;
  }
  length = strlen((const char *)styled) + 1u;
  for (size_t i = 0; i < length; i++)
    WR8(g_styled_label + (uint32_t)i, styled[i]);
  C->reg[kX86pEax] = g_styled_label;
  if (style == PromptLabelStyle::PadGlyph)
    g_pad_labels++;
  else
    g_keycap_labels++;
}

namespace {

__attribute__((constructor)) static void
x2_prompt_labels_register_override(void) {
  x86_register_override("XMen2.exe", 0x00619e30, override_00619e30);
}

} // namespace

void prompt_labels_report() {
  static int done;
  unsigned i;
  if (done++)
    return;
  x2_log_info("  Prompt labels: %lu keycap, %lu pad, %lu unchanged; %lu guest "
              "buffer allocation failure(s)\n",
              g_keycap_labels, g_pad_labels, g_unchanged, g_buffer_failures);

  if (!g_n_sites) {
    x2_log_info("        asked for by NOBODY in this run -- 0 call(s) "
                "reached FUN_00619e30, so nothing here is evidence about "
                "where a label goes.\n");
    return;
  }
  x2_log_info("        asked for from %u distinct call site(s)%s:\n", g_n_sites,
              g_site_overflow ? " (TABLE FULL -- later sites went unrecorded)"
                              : "");
  for (i = 0; i < g_n_sites; i++)
    x2_log_info("           return to 0x%08x  x%lu\n", g_sites[i],
                g_site_counts[i]);
  if (g_site_overflow)
    x2_log_info("           %lu call(s) from sites past the table\n",
                g_site_overflow);
}

} // namespace x2::native

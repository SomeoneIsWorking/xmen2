#include "guest_memory.h"
#include "x2_log.h"
/* Prompt glyph harvest at the retail text renderer.
 *
 * The game's font assets stay untouched. FUN_005ee780 performs the retail
 * wide-string layout and FUN_005ee400 emits each resulting quad. This owner
 * matches those calls back to the source wchar and retains the port's private
 * prompt rectangles with native-atlas UVs. Every call still reaches the retail
 * emitter: a private glyph's rectangle is collapsed to zero area first. This
 * preserves Alchemy's vertex and batch-finalization semantics (including a
 * string made of one prompt glyph) without drawing a stock-font pixel.
 * prompt_glyph_batch.cpp inserts the retained art at that finalized boundary.
 * A keyboard key (keycap_run.h) is drawn whole from shared art over the span
 * its edges reserve, so the binding's letters inside it are collapsed too.
 * In a font with an outline face (outline_text.hpp) every text glyph is
 * harvested the same way and drawn from the outline atlas instead.
 *
 * The string is the first STACK argument. An earlier detector read EDX, which
 * the retail body overwrites before use; I069 and
 * external/xmen2-decomp/docs/notes/text.md retain that failure because the
 * wrong pointer still decoded plausible text and made a false zero look
 * trustworthy.
 */
#include "prompt_glyph_draw.h"

#include "button_look.h"
#include "controller_picture.h"
#include "keycap_labels.h"
#include "keycap_run.h"
#include "outline_text.hpp"
#include "pad_glyph_codes.h"
#include "prompt_glyph_atlas.h" /* GENERATED: the port's own cells */
#include "prompt_glyph_metrics.h"
#include "prompt_glyph_quads.h"
#include "prompt_glyphs.h"
#include "prompt_string_census.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "guest_body.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long g_super_called;

/* The wide string is FUN_005ee780's FIRST STACK ARGUMENT, not EDX.
 *
 * Read out of the retail body: the prologue is `SUB ESP,0x2c` then four
 * pushes (EBX, EBP, ESI, EDI), putting ESP 0x3c below entry; the character
 * walk at 0x005ee7dc then does `MOV EAX,[ESP+0x40]` / `MOVZX EAX,word [EAX]`,
 * and 0x3c - 0x40 lands exactly on entry_esp+4. The entry prologue reads the
 * same slot as `[ESP+0x30]` before the pushes, which agrees.
 *
 * This detector previously read C->reg[kX86pEdx], on the strength of a
 * "__fastcall (ECX=owner, EDX=&wide buf)" note. EDX is not an input at all:
 * 0x005ee797 overwrites it from `[EDI+0x8]` before it is ever read. Whatever
 * the caller happened to leave in EDX often pointed at real wide text -- which
 * is why the wrong pointer still decoded as "Cyclops" and the legal screen and
 * read like a working instrument -- but it was never the string being drawn.
 * Every zero this file reported before that fix was measured against the wrong
 * memory (C267 is retracted on those grounds).
 */
static uint32_t glyph_loop_string(const CPU *C) {
  return RD32(C->reg[kX86pEsp] + 4u);
}

/* Which wchar the emitter is on.
 *
 * FUN_005ee400 does not say which character it is drawing, so the override
 * walks the same string in the same order and consumes one quad per wchar
 * THAT EMITS ONE. The exceptions are the drawer's own, read out of the body
 * (external/xmen2-decomp/docs/notes/text.md): a space and a tab advance the pen
 * without drawing, colour tokens (1000..1999) and absolute pen sets (>=3000)
 * draw nothing, and only wchar < 256 reaches the glyph path at all.
 *
 * If that model is wrong the cursor drifts and the wrong glyph is
 * intercepted, so the run CHECKS it: the number of quads the emitter
 * produced is compared against the number this walk predicted, and a
 * mismatch is reported rather than absorbed. */
static uint32_t g_cursor_string;
static unsigned g_cursor_index;
static uint32_t g_cursor_color;
static unsigned long g_intercepted, g_emitted_seen, g_predicted, g_desync;
static unsigned long g_unavailable_refused, g_color_refused, g_queue_refused;
static unsigned long g_sink_refused;
static unsigned long g_emitted_seen_before;
/* The keycap run the cursor is inside: its first character's rectangle and
   where its name starts. `picture` is the whole key it draws, -1 for a
   lettered one. */
static struct {
  int open;
  int picture;
  float left[4];
  unsigned name_at;
} g_cap = {0, -1, {}, 0u};
static unsigned long g_keys_drawn;
/* The outline font of the armed string and its plane scale; null for none. */
static const x2::native::OutlineFont *g_font;
static x2::native::OutlinePlaneScale g_plane;
static x2::native::OutlinePen g_pen;
static unsigned long g_outline_strings, g_outline_glyphs, g_outline_unscaled;
static unsigned long g_long_refused;

namespace x2::native {
int glyph_loop_emits_quad(uint16_t c) {
  if (c >= 256u)
    return 0; /* colour tokens, pen sets, markup */
  if (c == ' ' || c == '\t')
    return 0; /* advance without drawing */
  return 1;
}
} // namespace x2::native

/* The next wchar the emitter is about to draw, advancing the cursor. */
static uint16_t cursor_take(void) {
  while (g_cursor_string) {
    uint16_t c = RD16(g_cursor_string + (uint32_t)g_cursor_index * 2u);
    if (!c)
      return 0;
    g_cursor_index++;
    if (x2::native::glyph_loop_emits_quad(c))
      return c;
  }
  return 0;
}

/* The interception. The outer string override arms this only after it has
 * validated the batch colour and capacity for every native glyph. Each native
 * rectangle is retained, then its retail emitter call is super-called with a
 * zero-area rectangle. The call and its RET 0x20 remain the retail body's
 * responsibility; bypassing it removed the sole vertex from one-glyph labels
 * and therefore removed the drawNonIndexed finalizer we render through. */
/* The emitter's four engine-plane corners, at ESP+4..ESP+16. */
static void read_corners(const CPU *C, float corners[4]) {
  unsigned i;
  for (i = 0; i < 4u; i++) {
    uint32_t bits = RD32(C->reg[kX86pEsp] + (uint32_t)(i + 1u) * 4u);
    memcpy(&corners[i], &bits, 4);
  }
}

static void write_corners(CPU *C, const float corners[4]) {
  unsigned i;
  for (i = 0; i < 4u; i++) {
    uint32_t bits;
    memcpy(&bits, &corners[i], 4);
    WR32(C->reg[kX86pEsp] + (uint32_t)(i + 1u) * 4u, bits);
  }
}

/* Give the retail emitter a zero-area rectangle: it still owns vertex
   submission and its RET 0x20, but draws no stock-font pixel. */
static void collapse(CPU *C) {
  WR32(C->reg[kX86pEsp] + 12u, RD32(C->reg[kX86pEsp] + 4u));
  WR32(C->reg[kX86pEsp] + 16u, RD32(C->reg[kX86pEsp] + 8u));
}

/*
 * Where the emitter is about to write this glyph: ECX is the text writer and
 * [ECX] its batch, whose current vertex array is slot [batch+0x10] of the
 * array table at batch+4 and whose next vertex is base [batch+0x14] plus
 * count [batch+0x20] (FUN_005840a0 appends there). drawNonIndexed submits a
 * range of the same array (prompt_glyph_batch.cpp), so this key names the draw
 * that will place the quad. Read with checked reads: the emitter writes
 * through these same fields next, so an unreadable one is a broken model,
 * not a glyph to guess about.
 */
static struct x2::native::PromptVertexKey g_key;

static void read_key(const CPU *C) {
  uint32_t batch, slot, base, count;
  if (!guest_memory_try_read32(C->reg[kX86pEcx], &batch) ||
      !guest_memory_try_read32(batch + 0x10u, &slot) ||
      !guest_memory_try_read32(batch + 4u + slot * 4u, &g_key.vertex_array) ||
      !guest_memory_try_read32(batch + 0x14u, &base) ||
      !guest_memory_try_read32(batch + 0x20u, &count)) {
    x2_log_error("PROMPT DRAW: the text writer at ECX %08x has no readable "
                 "vertex cursor; the batch model is wrong, so no quad can be "
                 "placed by the draw that submits it.\n",
                 C->reg[kX86pEcx]);
    abort();
  }
  g_key.vertex = base + count;
}

static void retain_at(struct x2::native::PromptVertexKey key,
                      const struct x2::native::PromptQuad *quads,
                      unsigned count) {
  if (!x2::native::prompt_quads_put(key, quads, count)) {
    x2_log_error("PROMPT DRAW: reserved queue capacity was "
                 "lost inside one synchronous retail string; "
                 "atomic interception cannot continue.\n");
    abort();
  }
  g_intercepted += count;
}

static void retain(const struct x2::native::PromptQuad *quads, unsigned count) {
  retain_at(g_key, quads, count);
}

/* The colour this glyph draws in: colour tokens rewrite [ECX+8] mid-string. */
static uint32_t glyph_color(const CPU *C) {
  uint32_t color;
  return guest_memory_try_read32(C->reg[kX86pEcx] + 8u, &color)
             ? color
             : g_cursor_color;
}

/* Retain the outline runs the pen has closed, each at its own glyph's key. */
static void retain_outline_runs(void) {
  for (const x2::native::OutlinePlaced &placed : g_pen.placed()) {
    retain_at(placed.key, &placed.quad, 1u);
    g_outline_glyphs++;
  }
  g_pen.clear_placed();
}

/* A prompt glyph or keycap is next: the outline run before it ends first, so
   quads keep their layout order. */
static void close_outline_run(void) {
  g_pen.close();
  retain_outline_runs();
}

static void intercept_outline(CPU *C) {
  float corners[4];
  x2::native::OutlinePlaneScale plane = g_plane;

  read_corners(C, corners);
  if (corners[2] < corners[0])
    plane.x = -plane.x;
  if (corners[3] < corners[1])
    plane.y = -plane.y;
  const int queued = g_pen.add(*g_font, g_cursor_index - 1u, corners, plane,
                               g_key, glyph_color(C));
  retain_outline_runs();
  if (queued)
    collapse(C);
}

static void intercept_glyph(CPU *C, uint16_t c) {
  const struct x2_prompt_cell *cell = x2::native::prompt_glyph_cell(c);
  struct x2::native::PromptQuad q;
  float corners[4];

  if (!cell) {
    if (g_font && !x2::native::prompt_codepoint(c))
      intercept_outline(C);
    return;
  }
  close_outline_run();
  read_corners(C, corners);
  if (c == X2_PAD_GLYPH_GAMEPAD) {
    struct x2::native::PromptQuad picture[x2::native::kControllerPictureQuads];
    retain(picture, x2::native::controller_picture_quads(
                        corners, glyph_color(C), picture));
    collapse(C);
    return;
  }
  const struct x2_button_picture *art = x2::native::button_picture(c);
  if (!art) {
    x2_log_error("PROMPT DRAW: codepoint 0x%02x has a cell and no picture.\n",
                 c);
    abort();
  }
  q.u0 = art->u0;
  q.v0 = art->v0;
  q.u1 = art->u1;
  q.v1 = art->v1;
  q.codepoint = c;
  /* Keep the engine coordinates exactly as FUN_005ee400 receives them. The
     stock sink stores (x, 0, y), then the text batch's world/view/projection
     places that plane on screen. Inverting arg7's local glyph scale here was
     a false screen-space assumption and put otherwise-correct SVG art near
     the origin. */
  q.x0 = corners[0];
  q.y0 = corners[1];
  q.x1 = corners[2];
  q.y1 = corners[3];
  q.color = glyph_color(C);
  q.sheet = X2_KEYCAP_SHEET_ATLAS;
  retain(&q, 1u);
  collapse(C);
}

/* One glyph of a keycap run: the left edge opens it, the name's letters
   draw nothing, and the right edge draws the whole key. plan_string has
   already proved the run is well formed and its name has art. */
static void intercept_keycap(CPU *C, uint16_t c) {
  close_outline_run();
  if (c == X2_KEYCAP_GLYPH_PICTURE) {
    uint16_t text[3];
    for (unsigned i = 0; i < 3u; i++)
      text[i] = RD16(g_cursor_string + (g_cursor_index - 1u + i) * 2u);
    read_corners(C, g_cap.left);
    g_cap.open = 1;
    g_cap.picture = x2::native::key_picture_at(text, 3u, 0u);
    g_cap.name_at = g_cursor_index;
    collapse(C);
    return;
  }
  if (g_cap.picture >= 0) {
    if (g_cursor_index - g_cap.name_at == 2u) {
      float last[4];
      read_corners(C, last);
      const struct x2::native::PromptQuad key = x2::native::key_picture_quad(
          g_cap.left, last, g_cap.picture, g_cursor_color);
      retain(&key, 1u);
      g_cap.open = 0;
      g_cap.picture = -1;
      g_keys_drawn++;
    }
    collapse(C);
    return;
  }
  if (c == X2_KEYCAP_GLYPH_LEFT) {
    read_corners(C, g_cap.left);
    g_cap.open = 1;
    g_cap.picture = -1;
    g_cap.name_at = g_cursor_index;
  } else if (c == X2_KEYCAP_GLYPH_RIGHT) {
    uint16_t name[x2::native::kKeycapNameMax];
    struct x2::native::PromptQuad quads[x2::native::kKeycapQuads];
    const struct x2_keycap_art *art;
    const unsigned length = g_cursor_index - 1u - g_cap.name_at;
    float right[4];
    unsigned i;

    for (i = 0; i < length && i < x2::native::kKeycapNameMax; i++) {
      name[i] = RD16(g_cursor_string + (g_cap.name_at + i) * 2u);
    }
    art = x2::native::keycap_label_art(name, length);
    if (!art) {
      x2_log_error("PROMPT DRAW: a keycap run the plan accepted has no "
                   "label art at draw time; the cursor model is wrong.\n");
      abort();
    }
    read_corners(C, right);
    x2::native::keycap_quads(g_cap.left, right, art, g_cursor_color, quads);
    retain(quads, x2::native::kKeycapQuads);
    g_cap.open = 0;
    g_keys_drawn++;
  }
  collapse(C);
}

void x2_override_005ee400(CPU *C) {
  if (g_cursor_string) {
    uint16_t c = cursor_take();
    g_emitted_seen++;
    read_key(C);
    if (c == X2_KEYCAP_GLYPH_LEFT || c == X2_KEYCAP_GLYPH_PICTURE ||
        g_cap.open) {
      intercept_keycap(C, c);
    } else {
      intercept_glyph(C, c);
    }
  }
  x86_guest_body(C, "XMen2.exe", 0x005ee400u);
}

struct PromptStringPlan {
  unsigned emitted;
  unsigned native;
  int unavailable;
  int unterminated;
};

static struct PromptStringPlan
plan_string(uint32_t s, const x2::native::OutlineFont *font) {
  struct PromptStringPlan plan = {0};
  uint16_t wide[x2::native::kPromptWalkMax];
  /* The open key's edges: its name's letters are the key's, not outline text.
   */
  unsigned i, n, key_start = UINT_MAX, key_end = UINT_MAX, cap_end = UINT_MAX;
  for (n = 0; n < x2::native::kPromptWalkMax; n++) {
    wide[n] = RD16(s + (uint32_t)n * 2u);
    if (!wide[n])
      break;
  }
  plan.unterminated = n == x2::native::kPromptWalkMax;
  for (i = 0; i < n; i++) {
    const uint16_t c = wide[i];
    if (x2::native::glyph_loop_emits_quad(c))
      plan.emitted++;
    if (!x2::native::prompt_codepoint(c)) {
      const int in_key = key_start != UINT_MAX && i > key_start && i < key_end;
      if (font && !in_key && x2::native::glyph_loop_emits_quad(c) &&
          x2::native::outline_text_replaces(*font, c))
        plan.native++;
      continue;
    }
    if (c == X2_KEYCAP_GLYPH_LEFT) {
      const unsigned run = x2::native::keycap_run_length(wide, n, i);
      if (!run || !x2::native::prompt_glyph_cell(X2_KEYCAP_GLYPH_LEFT) ||
          !x2::native::prompt_glyph_cell(X2_KEYCAP_GLYPH_RIGHT) ||
          !x2::native::keycap_label_art(wide + i + 1u, run - 2u)) {
        plan.unavailable = 1;
        continue;
      }
      key_start = i;
      key_end = cap_end = i + run - 1u;
      plan.native += x2::native::kKeycapQuads;
    } else if (c == X2_KEYCAP_GLYPH_PICTURE) {
      if (x2::native::key_picture_at(wide, n, i) < 0 ||
          !x2::native::prompt_glyph_cell(c)) {
        plan.unavailable = 1;
        continue;
      }
      key_start = i;
      key_end = i + 3u;
      plan.native++;
    } else if (c == X2_KEYCAP_GLYPH_RIGHT) {
      if (i != cap_end)
        plan.unavailable = 1; /* an edge that closes no key */
    } else if (!x2::native::prompt_glyph_cell(c)) {
      plan.unavailable = 1;
    } else if (c == X2_PAD_GLYPH_GAMEPAD) {
      plan.native += x2::native::controller_picture_quad_count();
    } else {
      plan.native++;
    }
  }
  return plan;
}

/* The text batch's vtable (+0xc = FUN_005840a0, the vertex appender); the
   PC settings GUI writes through FUN_005f64f0's 2D list, which no
   drawNonIndexed finalizer places, so only this sink can be intercepted. */
constexpr uint32_t kTextBatchVtable = 0x0069c904u;
constexpr uint32_t kLinkedBase = 0x00400000u;

static int writes_text_batch(uint32_t writer) {
  uint32_t sink, vtable;
  return guest_memory_try_read32(writer, &sink) &&
         guest_memory_try_read32(sink, &vtable) &&
         vtable ==
             kTextBatchVtable - kLinkedBase + x86_module_base("XMen2.exe");
}

/* Engine plane units per record unit for this string: the text scale at
   arg5+8 and the plane scales FUN_005ee620 cached at arg7+0x1c/+0x20. */
static int read_plane_scale(const CPU *C,
                            x2::native::OutlinePlaneScale *plane) {
  uint32_t style, atlas, scale_bits, x_bits, y_bits;
  float scale, x, y;
  if (!guest_memory_try_read32(C->reg[kX86pEsp] + 0x14u, &style) ||
      !guest_memory_try_read32(C->reg[kX86pEsp] + 0x1cu, &atlas) ||
      !guest_memory_try_read32(style + 8u, &scale_bits) ||
      !guest_memory_try_read32(atlas + 0x1cu, &x_bits) ||
      !guest_memory_try_read32(atlas + 0x20u, &y_bits))
    return 0;
  memcpy(&scale, &scale_bits, 4);
  memcpy(&x, &x_bits, 4);
  memcpy(&y, &y_bits, 4);
  plane->x = fabsf(scale * x);
  plane->y = fabsf(scale * y);
  return plane->x > 0.0f && plane->y > 0.0f;
}

static void super_glyph_loop(CPU *C) {
  g_super_called++;
  x86_guest_body(C, "XMen2.exe", 0x005ee780u);
}

void x2_override_005ee780(CPU *C) {
  uint32_t s = glyph_loop_string(C);
  const x2::native::OutlineFont *font = NULL;
  int prompts;

  x2::native::prompt_string_census(s);
  if (!s) {
    super_glyph_loop(C);
    return;
  }
  prompts = x2::native::prompt_glyphs_enabled() &&
            x2::native::string_has_prompt_glyph(s, x2::native::kPromptWalkMax);
  if (x2::native::outline_text_enabled()) {
    font = x2::native::outline_text_string_font(C->reg[kX86pEcx]);
    if (font && !read_plane_scale(C, &g_plane)) {
      g_outline_unscaled++;
      font = NULL;
    }
  }
  /* The cursor is armed only for a string the port draws any of, so every
     other string's quads take the untouched path. */
  if (prompts || font) {
    struct PromptStringPlan plan = plan_string(s, font);
    uint32_t batch = RD32(C->reg[kX86pEsp] + 8u);
    uint32_t color;

    /* This decision is string-atomic. Once the retail loop starts, an
       earlier native glyph may already have been collapsed; discovering
       a later refusal then cannot restore the original string. Validate
       every precondition first, including the one-glyph case. */
    if (plan.unterminated) {
      g_long_refused++;
      super_glyph_loop(C);
      return;
    }
    if (plan.unavailable || !plan.native) {
      g_unavailable_refused += (unsigned long)prompts;
      super_glyph_loop(C);
      return;
    }
    if (!writes_text_batch(batch)) {
      g_sink_refused++;
      super_glyph_loop(C);
      return;
    }
    if (!guest_memory_try_read32(batch + 8u, &color)) {
      g_color_refused++;
      super_glyph_loop(C);
      return;
    }
    if (x2::native::prompt_quads_available() < plan.native) {
      g_queue_refused++;
      super_glyph_loop(C);
      return;
    }

    g_predicted += plan.emitted;
    g_emitted_seen_before = g_emitted_seen;
    g_cursor_string = s;
    g_cursor_index = 0;
    g_cursor_color = color;
    g_font = font;
    g_pen.begin(s);
    g_outline_strings += (unsigned long)(font != NULL);
    super_glyph_loop(C);
    close_outline_run();
    g_cursor_string = 0;
    g_font = NULL;
    g_cap.open = 0;
    g_cap.picture = -1;
    if (g_emitted_seen - g_emitted_seen_before != plan.emitted) {
      g_desync++;
      x2_log_error("PROMPT DRAW: quad/wchar DESYNC -- predicted %u "
                   "quad(s) for this string, the emitter produced "
                   "%lu. The cursor model is wrong, so an "
                   "interception may have hit the wrong glyph.\n",
                   plan.emitted, g_emitted_seen - g_emitted_seen_before);
    }
    return;
  }
  super_glyph_loop(C);
}

__attribute__((constructor)) static void x2_prompt_draw_register(void) {
  x86_register_override("XMen2.exe", 0x005ee780, x2_override_005ee780);
  x86_register_override("XMen2.exe", 0x005ee400, x2_override_005ee400);
}

namespace x2::native {
void prompt_draw_report(void) {
  x2::native::prompt_string_census_report();
  x2_log_error("PROMPT DRAW: %lu super-call(s) of the glyph loop\n",
               g_super_called);
  x2_log_error("PROMPT DRAW: %lu quad(s) intercepted for the port out of "
               "%lu the emitter produced for our strings (%lu predicted); "
               "%lu desync(s); %lu whole string(s) kept stock because a "
               "codepoint was not private, %lu because the engine batch color "
               "was unreadable, %lu because "
               "the frame queue lacked capacity, %lu because the writer "
               "was not the text batch\n",
               g_intercepted, g_emitted_seen, g_predicted, g_desync,
               g_unavailable_refused, g_color_refused, g_queue_refused,
               g_sink_refused);
  x2_log_error("PROMPT DRAW: %lu keyboard key(s) drawn whole from shared "
               "art\n",
               g_keys_drawn);
  x2_log_error("PROMPT DRAW: %lu string(s) in an outline font, %lu glyph(s) "
               "drawn from outline faces; %lu string(s) kept retail because "
               "their plane scale was unreadable, %lu because they ran past "
               "%u wchars\n",
               g_outline_strings, g_outline_glyphs, g_outline_unscaled,
               g_long_refused, x2::native::kPromptWalkMax);
  x2::native::outline_text_report();
  if (g_desync) {
    x2_log_error("PROMPT DRAW: the quad/wchar cursor DESYNCED -- the "
                 "harvested rectangles are not trustworthy.\n");
  }
}
} // namespace x2::native

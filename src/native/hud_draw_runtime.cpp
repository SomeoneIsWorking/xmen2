/* Native CHud presentation adapters. Retail submits sprite/text records and
   scene transforms here; rasterization occurs later. See
   external/xmen2-decomp/docs/notes/hud.md. */
#include "hud_draw_runtime.h"
#include "../input/menu_touch_gaps.hpp"
#include "../input/text_touch_layout.hpp"
#include "../input/touch_runtime.h"
#include "../presentation/aspect_fit.h"
#include "../presentation/hud_geometry.h"
#include "../presentation/hud_layout.h"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "hero_card_text.hpp"
#include "hud_portrait_position.h"
#include "settings_store.h"
#include "touch_menu_source.hpp"
#include "x86rt_native.h"

#include <atomic>
#include <lucent/cvar_c.h>
#include <lucent/log_c.h>
#include <math.h>
#include <mutex>
#include <string.h>

enum {
  VIEWPORT = 0x00a0a138u,
  PORTRAIT_CENTERS = 0x00a0a0ccu,
  POTION_CENTER = 0x00a0a0bcu,
  PARTY_DRAW = 0x005a43d0u,
  VITALS_DRAW = 0x005a3320u,
  INVENTORY_DRAW = 0x005a5170u,
  PORTRAIT_DRAW = 0x005a1ab0u,
  SPRITE_SUBMIT = 0x0059a140u,
  TEXT_SUBMIT = 0x005f11b0u,
  SCENE_MATRIX = 0x00570970u,
  MOUSE_OVERLAY_DRAW = 0x005fc100u,
  MENU_ICON_SIZE = 0x00683ffcu,
  MESSAGE_DRAW = 0x0059dc00u
};

typedef struct {
  int active;
  unsigned group;
  uint32_t portrait;
  int position_seen;
  x2::presentation::HudTransform transform;
} HudScope;

static HudScope g_scope;
static x2::presentation::LayoutViewport g_viewport;
static x2::presentation::HudSpace g_space, g_retail_space;
static x2::presentation::HudPlacement g_layout;
/* The last frame's prepare() chose the mobile layout. */
static int g_mobile;
/* What was drawn since the last publication, published whole each frame. */
static x2::presentation::HudRegions g_regions;
/* Where the game's mouse overlay last drew its menu-icon row, in output
   pixels; the relocated HUD's top row lines up with it. Negative until the
   overlay has drawn one. The overlay draws after the HUD, so a frame lines
   up with the row the previous frame drew. */
static float g_menu_row_top = -1.0f;
/* Inside the message draw while its bottom band holds the use prompt. */
static int g_prompt_scope;
/* A submit the port makes itself, drawn as it is given. */
static int g_own_submit;
static unsigned long g_groups[4], g_total[4], g_sprites, g_texts, g_matrices;
static unsigned long g_sprite_calls, g_text_calls, g_matrix_calls;
static unsigned g_trace_mask;

static void read_floats(uint32_t address, float *out, unsigned count) {
  for (unsigned i = 0; i < count; ++i)
    out[i] = (float)RDF32(address + i * 4u);
}
static void write_floats(uint32_t address, const float *values,
                         unsigned count) {
  for (unsigned i = 0; i < count; ++i)
    WRF32(address + i * 4u, values[i]);
}

/* The HUD space mapped onto the output: the one mapping every published
   region and relocated group goes through. */
static int prepare_space(void) {
  if (!x2::input::touch_runtime_viewport(&g_viewport))
    return 0;
  g_retail_space = x2::presentation::hud_space((float)RDF32(VIEWPORT + 0x10u),
                                               (float)RDF32(VIEWPORT + 0x48u),
                                               (float)RDF32(VIEWPORT + 0x4cu));
  const x2::config::Settings *settings = x2::config::settings_store();
  x2::presentation::AspectRect frame;
  if (!x2::presentation::aspect_fit((uint32_t)g_viewport.width,
                                    (uint32_t)g_viewport.height,
                                    settings->width, settings->height, &frame))
    return 0;
  g_space = g_retail_space;
  float pixel_x = g_space.width / (float)frame.width;
  float pixel_z = g_space.height / (float)frame.height;
  g_space.left -= (float)frame.x * pixel_x;
  g_space.top += (float)frame.y * pixel_z;
  g_space.width = g_viewport.width * pixel_x;
  g_space.height = g_viewport.height * pixel_z;
  g_viewport.safe_left = fmaxf(g_viewport.safe_left, (float)frame.x);
  g_viewport.safe_top = fmaxf(g_viewport.safe_top, (float)frame.y);
  g_viewport.safe_right = fmaxf(
      g_viewport.safe_right, g_viewport.width - (float)(frame.x + frame.width));
  g_viewport.safe_bottom =
      fmaxf(g_viewport.safe_bottom,
            g_viewport.height - (float)(frame.y + frame.height));
  return 1;
}

/* That mapping, plus the mobile layout when it is the one in use; the
   placement is published so the touch zones lay out around it. */
static int prepare(void) {
  const x2::config::Settings *settings = x2::config::settings_store();
  const int mobile = prepare_space() &&
                     x2::presentation::hud_layout_mobile(
                         &settings->hud, x2::input::touch_runtime_active()) &&
                     x2::presentation::hud_layout_build(
                         g_viewport, &settings->hud, g_menu_row_top, &g_layout);
  x2::input::touch_runtime_hud_placement(mobile ? &g_layout : NULL);
  g_mobile = mobile;
  return mobile;
}

static void placement(unsigned group, x2::presentation::HudSpace source,
                      x2::presentation::Rect target) {
  g_scope.active = 1;
  g_scope.group = group;
  g_scope.transform = x2::presentation::hud_fit(
      g_space, g_viewport.width, g_viewport.height, source, target);

  if (lucent_cvar_flag("hud.trace", 0) && !(g_trace_mask & (1u << group))) {
    g_trace_mask |= 1u << group;
    lucent_log_info("hud", "group %u source=(%g,%g %gx%g) affine=(%g,%g,%g)",
                    group, (double)source.left, (double)source.top,
                    (double)source.width, (double)source.height,
                    (double)g_scope.transform.scale,
                    (double)g_scope.transform.x, (double)g_scope.transform.z);
  }
}

static void capture_portrait(void *context, uint32_t portrait, float xyz[3]) {
  (void)context;
  if (g_scope.portrait != portrait)
    return;
  g_scope.position_seen = 1;
  unsigned slot = RD8(portrait + 0x4cu);
  if (slot >= 4)
    return;
  if (g_scope.active) {
    placement(3,
              x2::presentation::HudSpace{xyz[0] - 40.0f, xyz[2] + 40.0f, 80.0f,
                                         80.0f},
              g_layout.portraits[slot]);
  }
}

namespace x2::native {

void hud_party_draw(CPU *cpu) {
  HudScope saved = g_scope;
  g_scope = (HudScope){0};
  ++g_total[0];
  x2::input::touch_runtime_hud_regions(&g_regions);
  g_regions.portrait_mask = 0;
  g_regions.potion_mask = 0;
  g_regions.menu_icon_mask = 0;
  g_regions.use_prompt_mask = 0;
  if (prepare()) {
    uint32_t self = cpu->reg[kX86pEcx];
    placement(0,
              x2::presentation::HudSpace{(float)RDF32(self + 8u) - 24.0f,
                                         (float)RDF32(self + 16u) + 24.0f,
                                         48.0f, 48.0f},
              g_layout.selector);
  }
  g_groups[0] += (unsigned)g_scope.active;
  x86_guest_body(cpu, "XMen2.exe", PARTY_DRAW);
  g_scope = saved;
}

} // namespace x2::native

static void vitals_draw(CPU *cpu) {
  HudScope saved = g_scope;
  g_scope = (HudScope){0};
  if (prepare()) {
    uint32_t pos = RD32(cpu->reg[kX86pEsp] + 8u);
    float xyz[3];
    read_floats(pos, xyz, 3);
    float left = xyz[0] >= 256.0f ? xyz[0] - 131.0f : xyz[0];
    placement(1,
              x2::presentation::HudSpace{left, xyz[2] + 11.8f, 131.0f, 24.0f},
              g_layout.vitals);
  }
  ++g_total[1];
  g_groups[1] += (unsigned)g_scope.active;
  x86_guest_body(cpu, "XMen2.exe", VITALS_DRAW);
  g_scope = saved;
}

/*
 * CHud (005a5170) stacks three rows 20 units apart: money, drawn only for a
 * while after it changes, then health and energy. Each is a 20x20 icon (tops
 * at Z=222, 202, 182) with its count as text to the right (Z=212, 192, 172).
 * Each potion goes into its own ring, the icon filling it and the count as a
 * badge at its lower right, so the two are separate touch buttons; money goes
 * into its own box beside the rings. Every element is fitted from its OWN
 * source coordinates, so nothing here assumes where the viewport put the
 * column.
 */
enum InventoryRow { ROW_MONEY, ROW_HEALTH, ROW_ENERGY };

static InventoryRow row_of_icon(float top) {
  if (top > 212.0f)
    return ROW_MONEY;
  return top > 192.0f ? ROW_HEALTH : ROW_ENERGY;
}

static InventoryRow row_of_count(float z) {
  if (z > 202.0f)
    return ROW_MONEY;
  return z > 182.0f ? ROW_HEALTH : ROW_ENERGY;
}

static unsigned potion_of(InventoryRow row) {
  return row == ROW_HEALTH ? x2::presentation::kHudPotionHealth
                           : x2::presentation::kHudPotionEnergy;
}

/* The money notice's box in output pixels while it is drawn. */
static std::mutex g_money_lock;
static x2::presentation::Rect g_money;
static std::atomic<int> g_money_mask;
static int g_money_drawn;

static x2::presentation::HudTransform
potion_fit(x2::presentation::HudSpace source, x2::presentation::Rect target) {
  return x2::presentation::hud_fit(g_space, g_viewport.width, g_viewport.height,
                                   source, target);
}

static void inventory_draw(CPU *cpu) {
  HudScope saved = g_scope;
  g_scope = (HudScope){0};
  if (prepare()) {
    /* The whole column into both rings: what anything that is not an icon
       or a count (a scene matrix) is placed by. */
    const float left = g_retail_space.left +
                       g_retail_space.width * (float)RDF32(VIEWPORT + 0x58u);
    const x2::presentation::Rect rings = {
        g_layout.potions[0].left, g_layout.potions[0].top,
        g_layout.potions[x2::presentation::kHudPotions - 1].right,
        g_layout.potions[x2::presentation::kHudPotions - 1].bottom};
    placement(2, x2::presentation::HudSpace{left, 202.0f, 60.0f, 40.0f}, rings);
  }
  ++g_total[2];
  g_groups[2] += (unsigned)g_scope.active;
  g_money_drawn = 0;
  x86_guest_body(cpu, "XMen2.exe", INVENTORY_DRAW);
  {
    const std::lock_guard<std::mutex> lock(g_money_lock);
    g_money = g_layout.money;
    g_money_mask = g_scope.active && g_money_drawn;
  }
  if (g_scope.active) {
    float xyz[3];
    const uint32_t centers[] = {POTION_CENTER, 0x00a0a118u};
    for (unsigned i = 0; i < x2::presentation::kHudPotions; ++i) {
      read_floats(centers[i], xyz, 3);
      x2::presentation::hud_transform_point(
          potion_fit(x2::presentation::HudSpace{xyz[0] - 10.0f, xyz[2] + 10.0f,
                                                20.0f, 20.0f},
                     x2::presentation::hud_potion_icon(g_layout.potions[i])),
          xyz);
      write_floats(centers[i], xyz, 3);
      g_regions.potions[i] = g_layout.potions[i];
    }
    g_regions.potion_mask = (1u << x2::presentation::kHudPotions) - 1u;
  }
  g_scope = saved;
}

/*
 * The game's mouse overlay (005fc100) draws a pause menu icon and a team
 * menu icon, 32 pixels each, at the top centre and leaves their hit boxes for
 * its click handler (005f9eb0): each a left edge and a top in pointer space, S
 * = [00683ffc] units square, the left icon at 00a0a10c/00a0a114 and the right
 * at 00a0a124/00a0a12c. Pointer space is the HUD space the portrait and potion
 * centres use (Z up), so each icon is published through the same mapping to
 * output pixels, and a tap at its centre is the click the retail handler
 * already acts on.
 */
enum { MENU_ICON_LEFT = 0x00a0a10cu, MENU_ICON_RIGHT = 0x00a0a124u };

static x2::presentation::Rect menu_icon_region(uint32_t corner, float size) {
  const float half = size * 0.5f;
  return x2::presentation::hud_output_rect(
      g_space, g_viewport.width, g_viewport.height, (float)RDF32(corner) + half,
      (float)RDF32(corner + 8u) - half, half);
}

static void mouse_overlay_draw(CPU *cpu) {
  x86_guest_body(cpu, "XMen2.exe", MOUSE_OVERLAY_DRAW);
  /* Zero until the presenter has placed them: not drawn, nothing to tap. */
  if (RDF32(MENU_ICON_RIGHT) == 0.0 || !prepare_space())
    return;
  const float size = (float)RDF32(MENU_ICON_SIZE);
  g_regions.menu_icons[0] = menu_icon_region(MENU_ICON_LEFT, size);
  g_regions.menu_icons[1] = menu_icon_region(MENU_ICON_RIGHT, size);
  g_regions.menu_icon_mask = (1u << x2::presentation::kHudMenuIcons) - 1u;
  g_menu_row_top =
      fminf(g_regions.menu_icons[0].top, g_regions.menu_icons[1].top);
}

/*
 * The use prompt (FUN_0042eaf0, external/xmen2-decomp/docs/notes/hud.md) is a
 * type-0 GUI message: the message draw (0059dc00) lays its line out at the
 * bottom centre and puts a dark band (sprite icon 0x1b) behind all its type-0
 * lines. On touch, while the prompt is one of them, the band is grown to a
 * finger-sized button round its lines and published, and a tap is the Use
 * button the prompt names; a notice sharing the band (an XP award) sits inside
 * the button with it.
 */
enum {
  USE_PROMPT_HANDLE = 0x0070b7f0u,
  MESSAGE_HEAD = 0x21e5du * 4u,
  MESSAGE_TAIL = 0x21e5eu * 4u,
  MESSAGE_RECORDS = 0x21ae6u * 4u,
  MESSAGE_STRIDE = 0x15cu,
  MESSAGE_POOL = 10,
  MESSAGE_POSITION = 0x10u,
  MESSAGE_TEXT = 0x24u,
  MESSAGE_TARGET = 0x14cu,
  MESSAGE_TEXT_BYTES = 0x100u,
  MESSAGE_BACKDROP_ICON = 0x1bu
};
static constexpr uint32_t kNoMessage = 0xffffffffu;
/* The menus' button look: an orange frame round a dark fill, the fill lit
   while a finger is on it. */
static constexpr float kPromptFrame[4] = {0.95f, 0.45f, 0.08f, 0.95f};
static constexpr float kPromptFill[4] = {0.30f, 0.07f, 0.03f, 0.90f};
static constexpr float kPromptHeldFill[4] = {0.85f, 0.32f, 0.06f, 0.95f};
/* The frame's width as a share of a finger. */
static constexpr float kPromptFrameShare = 0.06f;
/* The type-0 line anchor (x, y, z), bottom centre (0059dc00). */
static constexpr uint32_t kPromptAnchor = 0x0081d798u;
/* How far the prompt is moved clear of the touch controls, in HUD units (z
   up): the band's submit measures it and the next message draw moves the
   anchor its line is laid out from by it. */
static float g_prompt_shift[2];
/* The prompt's message record, inside g_prompt_scope. */
static uint32_t g_prompt_record;
/* How far below the prompt's line the other lines' anchor goes, in HUD
   units: their band's top a button gap under the prompt's button. */
static float g_band_drop;
/* The type-0 anchor as the game left it, during a split draw. */
static float g_band_anchor[3];
/* Inside the draw of the band's other lines, which is our own call. */
static int g_band_scope;
static int g_own_message;
/* The other lines' band in output pixels, while it is drawn apart. */
static std::mutex g_band_lock;
static x2::presentation::Rect g_band;
static std::atomic<int> g_band_mask;

/* The record of player one's prompt when it is a line of the band, or 0. */
static uint32_t use_prompt_record(uint32_t gui) {
  const uint32_t prompt = RD32(USE_PROMPT_HANDLE);
  uint32_t index = RD32(gui + MESSAGE_HEAD);
  for (int i = 0; i < MESSAGE_POOL && index < (uint32_t)MESSAGE_POOL; ++i) {
    const uint32_t record = gui + MESSAGE_RECORDS + index * MESSAGE_STRIDE;
    if (RD8(record + 0x20u) && RD8(record + 0x158u) == 0 &&
        RD32(record + 0x124u) == prompt)
      return record;
    index = RD32(record);
  }
  return 0;
}

/* The prompt's words without its leading button token ("$GUARD1 Use ..."):
   on touch the band itself is the button. */
static void drop_button_token(uint32_t text, uint8_t *saved) {
  for (uint32_t i = 0; i < MESSAGE_TEXT_BYTES; ++i)
    saved[i] = RD8(text + i);
  if (saved[0] != '$')
    return;
  uint32_t words = 0;
  while (words < MESSAGE_TEXT_BYTES && saved[words] && saved[words] != ' ')
    ++words;
  while (words < MESSAGE_TEXT_BYTES && saved[words] == ' ')
    ++words;
  for (uint32_t i = 0; i < MESSAGE_TEXT_BYTES; ++i)
    WR8(text + i, words + i < MESSAGE_TEXT_BYTES ? saved[words + i] : 0);
}

static uint32_t message_record(uint32_t gui, uint32_t index) {
  return gui + MESSAGE_RECORDS + index * MESSAGE_STRIDE;
}

/* Out of the draw's list, as the draw itself unlinks an expired record. */
static void unlink_message(uint32_t gui, uint32_t index) {
  const uint32_t record = message_record(gui, index);
  const uint32_t next = RD32(record);
  const uint32_t prev = RD32(record + 4u);
  if (next != kNoMessage)
    WR32(message_record(gui, next) + 4u, prev);
  if (prev != kNoMessage)
    WR32(message_record(gui, prev), next);
  if (RD32(gui + MESSAGE_TAIL) == index)
    WR32(gui + MESSAGE_TAIL, prev);
  if (RD32(gui + MESSAGE_HEAD) == index)
    WR32(gui + MESSAGE_HEAD, next);
}

/* Back at the head of the list. */
static void push_message(uint32_t gui, uint32_t index) {
  const uint32_t record = message_record(gui, index);
  const uint32_t head = RD32(gui + MESSAGE_HEAD);
  WR32(record, head);
  WR32(record + 4u, kNoMessage);
  if (head != kNoMessage)
    WR32(message_record(gui, head) + 4u, index);
  else
    WR32(gui + MESSAGE_TAIL, index);
  WR32(gui + MESSAGE_HEAD, index);
}

/* The first visible type-0 line in the list, or 0. */
static uint32_t first_band_line(uint32_t gui) {
  uint32_t index = RD32(gui + MESSAGE_HEAD);
  for (int i = 0; i < MESSAGE_POOL && index < (uint32_t)MESSAGE_POOL; ++i) {
    const uint32_t record = message_record(gui, index);
    if (RD8(record + 0x20u) && RD8(record + 0x158u) == 0)
      return record;
    index = RD32(record);
  }
  return 0;
}

/*
 * The prompt is drawn apart from the band's other lines: the draw runs once
 * without the prompt's record, the other lines laid out from the anchor moved
 * beneath the prompt's button, then once over a list holding only the
 * prompt, which is drawn as it is when it is the band's only line. Each
 * record is updated once, by the pass that holds it.
 */
static void message_draw(CPU *cpu) {
  const uint32_t gui = cpu->reg[kX86pEcx];
  if (g_own_message) {
    x86_guest_body(cpu, "XMen2.exe", MESSAGE_DRAW);
    return;
  }
  g_band_mask = 0;
  const uint32_t record =
      x2::input::touch_runtime_overlay_visible() ? use_prompt_record(gui) : 0;
  if (record == 0 || !prepare_space()) {
    x86_guest_body(cpu, "XMen2.exe", MESSAGE_DRAW);
    return;
  }
  const uint32_t index = (record - message_record(gui, 0)) / MESSAGE_STRIDE;
  read_floats(kPromptAnchor, g_band_anchor, 3);
  const float *anchor = g_band_anchor;

  unlink_message(gui, index);
  const float beneath[3] = {anchor[0] + g_prompt_shift[0], anchor[1],
                            anchor[2] + g_prompt_shift[1] - g_band_drop};
  write_floats(kPromptAnchor, beneath, 3);
  g_band_scope = 1;
  g_own_message = 1;
  x2::guest::GuestCall(*cpu).thiscall(x2::native::exe_linked(MESSAGE_DRAW), gui,
                                      {});
  g_own_message = 0;
  g_band_scope = 0;

  const uint32_t head = RD32(gui + MESSAGE_HEAD);
  const uint32_t tail = RD32(gui + MESSAGE_TAIL);
  WR32(gui + MESSAGE_HEAD, index);
  WR32(gui + MESSAGE_TAIL, index);
  WR32(record, kNoMessage);
  WR32(record + 4u, kNoMessage);
  uint8_t saved[MESSAGE_TEXT_BYTES];
  drop_button_token(record + MESSAGE_TEXT, saved);
  const float moved[3] = {anchor[0] + g_prompt_shift[0], anchor[1],
                          anchor[2] + g_prompt_shift[1]};
  write_floats(kPromptAnchor, moved, 3);
  g_prompt_scope = 1;
  g_prompt_record = record;
  x86_guest_body(cpu, "XMen2.exe", MESSAGE_DRAW);
  g_prompt_scope = 0;
  write_floats(kPromptAnchor, anchor, 3);
  for (uint32_t i = 0; i < MESSAGE_TEXT_BYTES; ++i)
    WR8(record + MESSAGE_TEXT + i, saved[i]);
  /* An expired prompt has left the list: the draw freed it. */
  const bool kept = RD32(gui + MESSAGE_HEAD) == index;
  WR32(gui + MESSAGE_HEAD, head);
  WR32(gui + MESSAGE_TAIL, tail);
  if (kept)
    push_message(gui, index);
}

/* The other lines' band, moved in x with its lines, published as drawn. */
static void other_band_submit(CPU *cpu) {
  const uint32_t position = RD32(cpu->reg[kX86pEsp] + 4u);
  const uint32_t size = RD32(cpu->reg[kX86pEsp] + 8u);
  float old_position[3], extent[2];
  read_floats(position, old_position, 3);
  read_floats(size, extent, 2);
  const uint32_t line = first_band_line(cpu->reg[kX86pEcx]);
  const float shift =
      line ? (float)RDF32(line + MESSAGE_POSITION) - g_band_anchor[0] : 0.0f;
  const float placed[3] = {old_position[0] + shift, old_position[1],
                           old_position[2]};
  write_floats(position, placed, 3);
  x86_guest_body(cpu, "XMen2.exe", SPRITE_SUBMIT);
  write_floats(position, old_position, 3);
  const x2::presentation::Rect band = x2::presentation::hud_output_box(
      g_space, g_viewport.width, g_viewport.height,
      x2::presentation::HudSpace{placed[0], placed[2], extent[0], extent[1]});
  const std::lock_guard<std::mutex> lock(g_band_lock);
  g_band = band;
  g_band_mask = 1;
}

static void prompt_band_submit(CPU *cpu) {
  const uint32_t esp = cpu->reg[kX86pEsp];
  const uint32_t position = RD32(esp + 4u);
  const uint32_t size = RD32(esp + 8u);
  const uint32_t colour = RD32(esp + 12u);
  const auto plane = x2::native::live_scene_plane();
  float old_position[3], old_size[2];
  read_floats(position, old_position, 3);
  read_floats(size, old_size, 2);
  float old_colour[4];
  read_floats(colour, old_colour, 4);
  if (!plane) {
    x86_guest_body(cpu, "XMen2.exe", SPRITE_SUBMIT);
    return;
  }
  /* The line moves toward its anchor over a few frames: how far it is from
     where the unmoved anchor puts it. The band follows the line in z, not in
     x, which is the viewport middle's. */
  float line[3], target[3];
  read_floats(g_prompt_record + MESSAGE_POSITION, line, 3);
  read_floats(g_prompt_record + MESSAGE_TARGET, target, 3);
  /* No target yet: the line was put on the moved anchor this frame. */
  const bool targeted =
      target[0] != 0.0f || target[1] != 0.0f || target[2] != 0.0f;
  const float moved[2] = {
      targeted ? line[0] - target[0] + g_prompt_shift[0] : g_prompt_shift[0],
      targeted ? line[2] - target[2] + g_prompt_shift[1] : g_prompt_shift[1]};
  const float natural_top = old_position[2] - moved[1];
  const x2::input::SceneBox natural = x2::input::text_button(
      x2::input::SceneBox{old_position[0], natural_top - old_size[1],
                          old_position[0] + old_size[0], natural_top},
      x2::input::menu_finger_units(*plane));
  const x2::presentation::Rect natural_out = x2::presentation::hud_output_box(
      g_space, g_viewport.width, g_viewport.height,
      x2::presentation::HudSpace{natural.left, natural.top, natural.width(),
                                 natural.height()});
  /* The band is the line's height plus 2 above it and 6 below (0059dc00). */
  const float line_height = old_size[1] - 8.0f;
  const float line_z = natural_top - line_height * 0.5f - 2.0f;
  g_band_drop = line_z - natural.bottom +
                x2::input::kFooterGap * x2::input::menu_finger_units(*plane) +
                line_height * 0.5f + 2.0f;
  x2::presentation::Rect placed_out = natural_out;
  x2::input::touch_runtime_clear_of_controls(natural_out, &placed_out);
  g_prompt_shift[0] =
      (placed_out.left - natural_out.left) * g_space.width / g_viewport.width;
  g_prompt_shift[1] =
      (natural_out.top - placed_out.top) * g_space.height / g_viewport.height;
  /* Drawn round the line where it is now. */
  const x2::input::SceneBox button{
      natural.left + moved[0], natural.bottom + moved[1],
      natural.right + moved[0], natural.top + moved[1]};
  const float frame = kPromptFrameShare * x2::input::menu_finger_units(*plane);
  int held = 0;
  const bool lit = x2::input::touch_runtime_use_prompt(NULL, &held) && held;
  const float outer[3] = {button.left, old_position[1], button.top};
  const float outer_size[2] = {button.width(), button.height()};
  write_floats(position, outer, 3);
  write_floats(size, outer_size, 2);
  write_floats(colour, kPromptFrame, 4);
  {
    const uint32_t esp = cpu->reg[kX86pEsp];
    g_own_submit = 1;
    x2::guest::GuestCall(*cpu).thiscall(
        x2::native::exe_linked(SPRITE_SUBMIT), cpu->reg[kX86pEcx],
        {RD32(esp + 4u), RD32(esp + 8u), RD32(esp + 12u), RD32(esp + 16u),
         RD32(esp + 20u), RD32(esp + 24u), RD32(esp + 28u), RD32(esp + 32u)});
    g_own_submit = 0;
  }
  const float inner[3] = {button.left + frame, old_position[1],
                          button.top - frame};
  const float inner_size[2] = {button.width() - 2.0f * frame,
                               button.height() - 2.0f * frame};
  write_floats(position, inner, 3);
  write_floats(size, inner_size, 2);
  write_floats(colour, lit ? kPromptHeldFill : kPromptFill, 4);
  x86_guest_body(cpu, "XMen2.exe", SPRITE_SUBMIT);
  write_floats(position, old_position, 3);
  write_floats(size, old_size, 2);
  write_floats(colour, old_colour, 4);
  g_regions.use_prompt = x2::presentation::hud_output_box(
      g_space, g_viewport.width, g_viewport.height,
      x2::presentation::HudSpace{button.left, button.top, button.width(),
                                 button.height()});
  g_regions.use_prompt_mask = 1;
}

static void portrait_draw(CPU *cpu) {
  HudScope saved = g_scope;
  uint32_t portrait = cpu->reg[kX86pEcx];
  unsigned slot = RD8(portrait + 0x4cu);
  g_scope = (HudScope){0};
  g_scope.active = prepare();
  g_scope.portrait = portrait;
  ++g_total[3];
  x86_guest_body(cpu, "XMen2.exe", PORTRAIT_DRAW);
  g_groups[3] += (unsigned)(g_scope.active && g_scope.position_seen);
  if (slot < 4 && g_scope.position_seen && g_viewport.width > 0) {
    float xyz[3];
    uint32_t address = PORTRAIT_CENTERS + slot * 12u;
    read_floats(address, xyz, 3);
    if (g_scope.active) {
      x2::presentation::hud_transform_point(g_scope.transform, xyz);
      write_floats(address, xyz, 3);
    }
    if (RD8(portrait + 0x18u)) {
      g_regions.portraits[slot] =
          g_scope.active
              ? g_layout.portraits[slot]
              : x2::presentation::hud_output_rect(g_space, g_viewport.width,
                                                  g_viewport.height, xyz[0],
                                                  xyz[2], 20.0f);
      g_regions.portrait_mask |= 1u << slot;
    } else {
      g_regions.portrait_mask &= ~(1u << slot);
    }
  }
  g_scope = saved;
}

static void sprite_submit(CPU *cpu) {
  if (g_own_submit) {
    x86_guest_body(cpu, "XMen2.exe", SPRITE_SUBMIT);
    return;
  }
  ++g_sprite_calls;
  if (g_prompt_scope &&
      RD32(cpu->reg[kX86pEsp] + 24u) == (uint32_t)MESSAGE_BACKDROP_ICON) {
    prompt_band_submit(cpu);
    return;
  }
  if (g_band_scope &&
      RD32(cpu->reg[kX86pEsp] + 24u) == (uint32_t)MESSAGE_BACKDROP_ICON) {
    other_band_submit(cpu);
    return;
  }
  if (!g_scope.active) {
    x86_guest_body(cpu, "XMen2.exe", SPRITE_SUBMIT);
    return;
  }
  uint32_t position = RD32(cpu->reg[kX86pEsp] + 4u);
  uint32_t size = RD32(cpu->reg[kX86pEsp] + 8u);
  float old_position[3], old_size[2], point[3], dimensions[2];
  read_floats(position, old_position, 3);
  read_floats(size, old_size, 2);
  memcpy(point, old_position, sizeof point);
  x2::presentation::HudTransform transform = g_scope.transform;
  if (g_scope.group == 2) {
    const InventoryRow row = row_of_icon(old_position[2]);
    const x2::presentation::HudSpace source{old_position[0], old_position[2],
                                            old_size[0], old_size[1]};
    if (row == ROW_MONEY) {
      g_money_drawn = 1;
      transform =
          potion_fit(source, x2::presentation::hud_money_icon(g_layout.money));
    } else {
      transform = potion_fit(source, x2::presentation::hud_potion_icon(
                                         g_layout.potions[potion_of(row)]));
    }
  }
  x2::presentation::hud_transform_point(transform, point);
  for (unsigned i = 0; i < 2; ++i)
    dimensions[i] = old_size[i] * transform.scale;
  write_floats(position, point, 3);
  write_floats(size, dimensions, 2);
  /* Retail spins the energy icon (rotation = game time + 1, 005a5838) and
     holds health at 0. In a ring each potion is a button, so both stand
     still. The argument is by value, so the caller never reads it back. */
  if (g_scope.group == 2)
    WRF32(cpu->reg[kX86pEsp] + 16u, 0.0f);
  x86_guest_body(cpu, "XMen2.exe", SPRITE_SUBMIT);
  write_floats(position, old_position, 3);
  write_floats(size, old_size, 2);
  ++g_sprites;
}

static void text_submit(CPU *cpu) {
  ++g_text_calls;
  if (!g_scope.active) {
    const uint32_t esp = cpu->reg[kX86pEsp];
    const int32_t drop = x2::native::hero_card_text_drop(RD32(esp));
    if (drop != 0)
      WR32(esp + 12u, RD32(esp + 12u) - (uint32_t)drop);
    x86_guest_body(cpu, "XMen2.exe", TEXT_SUBMIT);
    return;
  }
  uint32_t args = cpu->reg[kX86pEsp] + 8u;
  uint32_t original[5];
  for (unsigned i = 0; i < 5; ++i)
    original[i] = RD32(args + i * 4u);
  float xyz[3] = {(float)(int32_t)original[0], 0, (float)(int32_t)original[1]};
  /* A count: its own 16-unit line, fitted into the ring's badge, or for
     money the total beside its icon. */
  x2::presentation::HudTransform transform = g_scope.transform;
  if (g_scope.group == 2) {
    const InventoryRow row = row_of_count(xyz[2]);
    const x2::presentation::HudSpace source{xyz[0], xyz[2], 16.0f, 16.0f};
    transform =
        row == ROW_MONEY
            ? potion_fit(source,
                         x2::presentation::hud_money_total(g_layout.money))
            : potion_fit(source, x2::presentation::hud_potion_count(
                                     g_layout.potions[potion_of(row)]));
  }
  x2::presentation::hud_transform_point(transform, xyz);
  WR32(args, (uint32_t)(int32_t)lroundf(xyz[0]));
  WR32(args + 4u, (uint32_t)(int32_t)lroundf(xyz[2]));
  for (unsigned i = 2; i < 4; ++i)
    WR32(args + i * 4u, (uint32_t)(int32_t)lroundf((float)(int32_t)original[i] *
                                                   transform.scale));
  WRF32(args + 16u, (float)RDF32(args + 16u) * transform.scale);
  x86_guest_body(cpu, "XMen2.exe", TEXT_SUBMIT);
  for (unsigned i = 0; i < 5; ++i)
    WR32(args + i * 4u, original[i]);
  ++g_texts;
}

static void scene_matrix(CPU *cpu) {
  ++g_matrix_calls;
  if (!g_scope.active) {
    x86_guest_body(cpu, "XMen2.exe", SCENE_MATRIX);
    return;
  }
  uint32_t address = RD32(cpu->reg[kX86pEsp] + 4u);
  float original[16], matrix[16];
  read_floats(address, original, 16);
  memcpy(matrix, original, sizeof matrix);
  x2::presentation::hud_transform_matrix(g_scope.transform, matrix);
  write_floats(address, matrix, 16);
  x86_guest_body(cpu, "XMen2.exe", SCENE_MATRIX);
  write_floats(address, original, 16);
  ++g_matrices;
}

namespace x2::native {

bool hud_minimap_target(HudDisc *out) {
  const x2::presentation::Rect box = g_layout.minimap;
  if (!g_mobile || !(box.right > box.left))
    return false;
  const float unit_x = g_space.width / g_viewport.width;
  const float unit_z = g_space.height / g_viewport.height;
  out->x = g_space.left + (box.left + box.right) * 0.5f * unit_x;
  out->z = g_space.top - (box.top + box.bottom) * 0.5f * unit_z;
  out->radius = (box.right - box.left) * 0.5f * unit_z;
  out->box = box;
  return true;
}

bool hud_money_notice(x2::presentation::Rect *out) {
  const std::lock_guard<std::mutex> lock(g_money_lock);
  if (!g_money_mask)
    return false;
  *out = g_money;
  return true;
}

bool hud_message_band(x2::presentation::Rect *out) {
  const std::lock_guard<std::mutex> lock(g_band_lock);
  if (!g_band_mask)
    return false;
  *out = g_band;
  return true;
}

void hud_draw_report() {
  lucent_log_info("hud",
                  "mobile groups party %lu/%lu, vitals %lu/%lu, inventory "
                  "%lu/%lu, portraits %lu/%lu; transformed sprite %lu/%lu, "
                  "text %lu/%lu, scene %lu/%lu submissions",
                  g_groups[0], g_total[0], g_groups[1], g_total[1], g_groups[2],
                  g_total[2], g_groups[3], g_total[3], g_sprites,
                  g_sprite_calls, g_texts, g_text_calls, g_matrices,
                  g_matrix_calls);
  x2::native::hud_portrait_position_report();
}

} // namespace x2::native

__attribute__((constructor)) static void register_hud(void) {
  x86_register_override("XMen2.exe", VITALS_DRAW, vitals_draw);
  x86_register_override("XMen2.exe", INVENTORY_DRAW, inventory_draw);
  x86_register_override("XMen2.exe", PORTRAIT_DRAW, portrait_draw);
  x86_register_override("XMen2.exe", SPRITE_SUBMIT, sprite_submit);
  x86_register_override("XMen2.exe", TEXT_SUBMIT, text_submit);
  x86_register_override("XMen2.exe", SCENE_MATRIX, scene_matrix);
  x86_register_override("XMen2.exe", MOUSE_OVERLAY_DRAW, mouse_overlay_draw);
  x86_register_override("XMen2.exe", MESSAGE_DRAW, message_draw);
  x2::native::hud_portrait_position_mapper(capture_portrait, NULL);
}

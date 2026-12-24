#include "options_volume_bar.hpp"

#include "guest_body.h"
#include "guest_modules.h"
#include "menu_item_access.hpp"
#include "menu_item_memory.hpp"
#include "menu_scene.hpp"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {

namespace item = x2::native::menu_item;
namespace menu_scene = x2::native::menu_scene;
using x2::input::SceneBox;

/* CMenuItemBar's draw (vtable 0x006a042c +0x20). */
constexpr std::uint32_t kBarDraw = x2::symbols::xmen2::MenuItemBar_Draw;
/* CMenuItemBar+0x40, its level from 0 to 1; its sprite sheet and style, and
   its fade (vt+0x0c, on x87). */
constexpr std::uint32_t kBarFill = 0x40u;
constexpr std::uint32_t kBarSheet = 0xacu;
constexpr std::uint32_t kBarStyle = 0xadu;
constexpr std::uint32_t kSlotFade = 0x0cu;

/* A bar's empty track sits this much behind its fill, grey at this share of
   the fill's brightest channel. */
constexpr float kTrackDepth = 1.0F;
constexpr float kTrackShade = 0.45F;
/* The dark ring around a bar, the panel's own ring colour as shares of the
   bar's brightest channel, and its width in scene units. */
constexpr std::array<float, 3> kTrackRing = {0.18F, 0.04F, 0.0F};
constexpr float kTrackEdge = 1.2F;
/* The share of a bar's width its slanted ends take; copies stepped along
   that slant and to each side make the ring. */
constexpr float kBarSlant = 0.028F;
constexpr std::array<std::pair<float, float>, 6> kTrackRingSteps = {
    {{-1.0F, -1.0F},
     {1.0F, -1.0F},
     {-1.0F, 0.0F},
     {1.0F, 0.0F},
     {-1.0F, 1.0F},
     {1.0F, 1.0F}}};

int s16(std::uint32_t address) {
  return static_cast<std::int16_t>(RD16(address));
}

std::uint16_t word(float value) {
  return static_cast<std::uint16_t>(
      static_cast<std::int16_t>(std::lround(value)));
}

/* The bar's whole length in a grey of its own colour's brightness, the
   same quad of its sheet, under the fill retail draws next, or under a fill to
   `level` of a setting retail does not know. */
void queue_track(const CPU &cpu, std::uint32_t self, const SceneBox &bar,
                 std::optional<float> level) {
  x2::guest::GuestCall call(cpu);
  menu_scene::Vectors vectors;
  if (!vectors) {
    return;
  }
  /* `bar` is the item's own box, so the track covers exactly the fill. */
  float rgba[4] = {};
  menu_scene::style_rgba(call, RD8(self + kBarStyle), rgba);
  call.virtual_call(self, kSlotFade);
  rgba[3] = static_cast<float>(call.x87_result());
  const float bright = std::max({rgba[0], rgba[1], rgba[2]});
  const float grey = kTrackShade * bright;
  float ring_rgba[4] = {kTrackRing[0] * bright, kTrackRing[1] * bright,
                        kTrackRing[2] * bright, rgba[3]};
  const float slope = kBarSlant * bar.width() / bar.height();
  for (const auto &[side, up] : kTrackRingSteps) {
    const float dx = (side + up * slope) * kTrackEdge;
    const float dz = up * kTrackEdge;
    menu_scene::queue_sprite(
        call, vectors,
        {bar.left + dx, bar.bottom + dz, bar.right + dx, bar.top + dz},
        static_cast<float>(s16(self + item::kDepth)) + 2.0F * kTrackDepth,
        ring_rgba, RD8(self + kBarSheet));
  }
  const float track_rgba[4] = {grey, grey, grey, rgba[3]};
  menu_scene::queue_sprite(call, vectors, bar,
                           static_cast<float>(s16(self + item::kDepth)) +
                               kTrackDepth,
                           track_rgba, RD8(self + kBarSheet));
  if (level) {
    menu_scene::queue_sprite(
        call, vectors,
        {bar.left, bar.bottom, bar.left + *level * bar.width(), bar.top},
        static_cast<float>(s16(self + item::kDepth)), rgba,
        RD8(self + kBarSheet));
  }
}

/* A bar's draw: in its row on Options, retail's elsewhere. */
void draw_bar(CPU *cpu, std::uint32_t self) {
  const auto place = x2::native::options_screen_bar(self);
  if (!place) {
    x86_guest_body(cpu, "XMen2.exe", kBarDraw);
    return;
  }
  if (!place->box) {
    cpu->reg[kX86pEsp] += 4u;
    return;
  }
  const std::array<std::uint32_t, 4> fields{item::kBoxLeft, item::kBoxTop,
                                            item::kBoxWidth, item::kBoxHeight};
  const SceneBox &box = *place->box;
  const std::array<float, 4> moved{box.left, box.top, box.width(),
                                   box.height()};
  std::array<std::uint16_t, 4> kept{};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    kept[i] = RD16(self + fields[i]);
    WR16(self + fields[i], word(moved[i]));
  }
  queue_track(*cpu, self, item::box(self), place->level);
  if (place->level) {
    cpu->reg[kX86pEsp] += 4u;
  } else {
    x86_guest_body(cpu, "XMen2.exe", kBarDraw);
  }
  for (std::size_t i = 0; i < fields.size(); ++i) {
    WR16(self + fields[i], kept[i]);
  }
}

} // namespace

float x2::native::volume_bar_level(guest::GuestCall &call, std::uint32_t self) {
  if (self == 0u) {
    return 0.0F;
  }
  call.thiscall(exe_linked(item::kRefresh), self);
  return RDF32(self + kBarFill);
}

extern "C" void x2_override_005bdac0(CPU *cpu) {
  draw_bar(cpu, cpu->reg[kX86pEcx]);
}

__attribute__((constructor)) static void x2_volume_bar_register(void) {
  x86_register_override("XMen2.exe", kBarDraw, x2_override_005bdac0);
}

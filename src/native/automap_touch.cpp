/*
 * CMenuAutoMap on touch (docs/touch-play.md,
 * external/xmen2-decomp/docs/notes/menus.md): the map is the game's own screen
 * and a finger moves it the way a phone's map moves. A drag that starts off
 * every touch button keeps the ground under the finger; retail's held-button
 * pan and turn (0x210 and 0x211, steering by the pointer's offset from the
 * middle) are not run for a finger. The Rotate prompt's two buttons
 * (text_item_touch.cpp) turn the map while held, at the rate the update turns
 * it for a full camera axis.
 *
 * The zoom (automap_zoom.hpp) is the port's: the wheel, two fingers, and the
 * camera axis the screen does not use, up and down.
 */
#include "automap_touch.hpp"

#include "../input/touch_runtime.h"
#include "../input/touch_targets.hpp"
#include "automap_zoom.hpp"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "menu_item_access.hpp"
#include "retail_menu_model.hpp"
#include "win32_mouse.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

using x2::native::exe_linked;
using x2::presentation::ScenePoint;

/* CMenuAutoMap's update and onMouse(x, z, wparam, message, lparam), ret
   0x14 (vtable 0x0069e4c4). */
constexpr std::uint32_t kInit = 0x005afae0u;
constexpr std::uint32_t kUpdate = 0x005afbd0u;
constexpr std::uint32_t kOnMouse = 0x005afe30u;
/* The map's bounds (low x, y; high x, y), where it looks (x, y, z) and its
   turn, read at init (FUN_005afae0). */
constexpr std::uint32_t kLow = 0x18dcu;
constexpr std::uint32_t kHigh = 0x18e4u;
constexpr std::uint32_t kAt = 0x18ecu;
constexpr std::uint32_t kTurn = 0x18f8u;
/* The update turns by the camera axis times this. */
constexpr std::uint32_t kTurnStep = 0x00682f98u;
/* The view's map scale, scene units per world unit (FUN_005a0150). */
constexpr std::uint32_t kMapScale = 0x008a61c8u;

constexpr std::uint32_t kButtonDown = 0x201u;
constexpr std::uint32_t kButtonUp = 0x202u;
constexpr std::uint32_t kPointerMove = 0x200u;
constexpr std::uint32_t kWheel = x2::native::kWmMouseWheel;

/* CMenuMgr and its vt+0x128 (axis, player), a float; axis 3 is the camera's
   up and down. */
constexpr std::uint32_t kMenuManager = 0x005d8920u;
constexpr std::uint32_t kAxis = 0x128u;
constexpr std::uint32_t kCameraUpDown = 3u;
/* An axis below this is at rest, as the update takes its own. */
constexpr float kAtRest = 0.5F;
/* How many times nearer an update of the full axis and a wheel step go. */
constexpr float kZoomPerUpdate = 1.025F;
constexpr float kZoomPerWheel = 1.15F;

/* The menu's texts by number, and their setter (index, text). */
constexpr std::uint32_t kTexts = 0x2f4u;
constexpr std::uint32_t kSetText = 0x005bc6b0u;
/* Hands the menu's texts to its footers, a colour (`~05`) before each. */
constexpr std::uint32_t kShowTexts = 0x005ae6b0u;
constexpr char kColour = '~';
constexpr std::size_t kColourLength = 3u;
constexpr std::uint32_t kRotateText = 2u;
constexpr std::string_view kRotateItem = "desctext3";
constexpr std::string_view kZoomPrompt = "  $CAMERA_UP$CAMERA_DOWN Zoom";

bool on_touch() { return x2::input::touch_runtime_active() != 0; }

float f32(std::uint32_t address) { return static_cast<float>(RDF32(address)); }

class AutomapTouch {
public:
  void turn(int direction) { turn_ = direction; }

  void opened() {
    zoom_.opened();
    drag_.reset();
    prompt_.reset();
  }

  /* The wheel, about the pointer. */
  void wheel(std::uint32_t self, ScenePoint point, std::int32_t delta) {
    const float steps =
        static_cast<float>(delta) / static_cast<float>(x2::native::kWheelDelta);
    zoom_.by(self, std::pow(kZoomPerWheel, steps), point);
  }

  /* The camera axis about the middle, two fingers about the first. Before
     the update, which hands the place to the view. */
  void zoom(const CPU &cpu, std::uint32_t self) {
    x2::guest::GuestCall call(cpu);
    const std::uint32_t manager = call.cdecl_call(exe_linked(kMenuManager));
    call.virtual_call(manager, kAxis, {kCameraUpDown, 0u});
    const auto axis = static_cast<float>(call.x87_result());
    if (std::fabs(axis) > kAtRest) {
      zoom_.by(self, std::pow(kZoomPerUpdate, axis),
               x2::native::AutomapZoom::middle());
    }
    const float pinch = x2::input::touch_runtime_take_pinch();
    if (drag_ && pinch != 1.0F) {
      zoom_.by(self, pinch, drag_->last);
      drag_ = Drag{drag_->last, drag_->last, x2::native::automap_view(self)};
    }
  }

  /* A pan covers the same way on the screen at every zoom. `from` is where
     the map looked before the update. */
  void pan(std::uint32_t self, x2::input::MapPoint from) const {
    if (zoom_.zoom() == 1.0F) {
      return;
    }
    const x2::input::MapPoint to = x2::native::automap_view(self).at;
    x2::native::automap_look_at(self,
                                {from.x + (to.x - from.x) / zoom_.zoom(),
                                 from.y + (to.y - from.y) / zoom_.zoom()});
  }

  /* The Rotate prompt names the zoom too, except on touch, where it is two
     buttons. */
  void prompt(const CPU &cpu, std::uint32_t self) {
    if (prompt_ == !on_touch()) {
      return;
    }
    x2::guest::GuestCall call(cpu);
    const std::uint32_t item =
        x2::native::menu_item::named(call, self, kRotateItem);
    if (item == 0u) {
      return;
    }
    std::string text(x2::guest::guest_string(
        call.virtual_call(item, x2::native::menu_item::kSlotText)));
    if (text.starts_with(kColour)) {
      text.erase(0, kColourLength);
    }
    if (const auto at = text.find(kZoomPrompt); at != std::string::npos) {
      text.erase(at);
    }
    prompt_ = !on_touch();
    if (*prompt_) {
      text += kZoomPrompt;
    }
    const x2::guest::GuestText line(text);
    call.thiscall(exe_linked(kSetText), self + kTexts,
                  {kRotateText, line.address()});
    call.thiscall(exe_linked(kShowTexts), self);
  }

  /* The Rotate hold, before the update hands the turn to the view. */
  void update(std::uint32_t self) {
    const int direction = std::exchange(turn_, 0);
    if (direction != 0) {
      WRF32(self + kTurn, f32(self + kTurn) - static_cast<float>(direction) *
                                                  f32(exe_linked(kTurnStep)));
    }
  }

  /* A finger's pointer message. */
  void pointer(std::uint32_t self, ScenePoint point, std::uint32_t message) {
    if (message == kButtonDown) {
      drag_.reset();
      if (!x2::input::touch_targets().holding()) {
        drag_ = Drag{point, point, x2::native::automap_view(self)};
      }
    } else if (message == kPointerMove && drag_) {
      drag_->last = point;
      const x2::input::MapPoint at = x2::input::automap_dragged(
          drag_->view, {point.x - drag_->start.x, point.z - drag_->start.z},
          x2::native::automap_scale());
      x2::native::automap_look_at(self, at);
    } else if (message == kButtonUp) {
      drag_.reset();
    }
  }

private:
  struct Drag {
    ScenePoint start;
    ScenePoint last;
    x2::input::MapView view;
  };
  std::optional<Drag> drag_;
  int turn_ = 0;
  x2::native::AutomapZoom zoom_;
  std::optional<bool> prompt_; /* whether it names the zoom */
};

AutomapTouch g_automap_touch;

} // namespace

namespace x2::native {

void automap_touch_turn(int direction) { g_automap_touch.turn(direction); }

input::MapView automap_view(std::uint32_t menu) {
  return {{f32(menu + kAt), f32(menu + kAt + 4u)},
          f32(menu + kTurn),
          {f32(menu + kLow), f32(menu + kLow + 4u)},
          {f32(menu + kHigh), f32(menu + kHigh + 4u)}};
}

void automap_look_at(std::uint32_t menu, input::MapPoint at) {
  WRF32(menu + kAt, at.x);
  WRF32(menu + kAt + 4u, at.y);
}

float automap_scale() { return f32(exe_linked(kMapScale)); }

} // namespace x2::native

extern "C" void x2_override_005afae0(CPU *cpu) {
  x86_guest_body(cpu, "XMen2.exe", kInit);
  g_automap_touch.opened();
}

extern "C" void x2_override_005afbd0(CPU *cpu) {
  const std::uint32_t self = cpu->reg[kX86pEcx];
  if (on_touch()) {
    g_automap_touch.update(self);
  }
  g_automap_touch.prompt(*cpu, self);
  g_automap_touch.zoom(*cpu, self);
  const x2::input::MapPoint from = x2::native::automap_view(self).at;
  x86_guest_body(cpu, "XMen2.exe", kUpdate);
  g_automap_touch.pan(self, from);
}

extern "C" void x2_override_005afe30(CPU *cpu) {
  const std::uint32_t esp = cpu->reg[kX86pEsp];
  const std::uint32_t self = cpu->reg[kX86pEcx];
  const auto x = static_cast<std::int32_t>(RD32(esp + 4u));
  const auto z = static_cast<std::int32_t>(RD32(esp + 8u));
  const std::uint32_t message = RD32(esp + 16u);
  if (message == kWheel) {
    g_automap_touch.wheel(self, {static_cast<float>(x), static_cast<float>(z)},
                          static_cast<std::int32_t>(RD32(esp + 20u)));
  }
  if (!on_touch()) {
    x86_guest_body(cpu, "XMen2.exe", kOnMouse);
    return;
  }
  g_automap_touch.pointer(self, {static_cast<float>(x), static_cast<float>(z)},
                          message);
  /* The footers are the base onMouse's, as retail passes every message. */
  x2::guest::GuestCall call(*cpu);
  const std::uint32_t handled = call.thiscall(
      exe_linked(x2::menu::kMenuOnMouse), self,
      {static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(z),
       RD32(esp + 12u), message, RD32(esp + 20u)});
  cpu->reg[kX86pEax] = (cpu->reg[kX86pEax] & ~0xffu) | (handled & 0xffu);
  cpu->reg[kX86pEsp] += 4u + 20u;
}

__attribute__((constructor)) static void x2_automap_touch_register(void) {
  x86_register_override("XMen2.exe", kInit, x2_override_005afae0);
  x86_register_override("XMen2.exe", kUpdate, x2_override_005afbd0);
  x86_register_override("XMen2.exe", kOnMouse, x2_override_005afe30);
}

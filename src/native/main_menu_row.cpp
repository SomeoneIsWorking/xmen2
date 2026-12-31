#include "main_menu_row.hpp"
#include "kept_state.h"

#include "../input/touch_cards.hpp"
#include "game_update.hpp"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "menu_action.hpp"
#include "menu_item_access.hpp"
#include "menu_item_memory.hpp"
#include "menu_scene.hpp"
#include "menu_text.hpp"
#include "mod_session.hpp"
#include "option_card.hpp"
#include "retail_menu_model.hpp"
#include "x86rt_native.h"

namespace {

namespace xmlb = x2::native::xmlb;
namespace item = x2::native::menu_item;
namespace menu_scene = x2::native::menu_scene;
using x2::input::SceneBox;
using x2::native::kMainMenuSeventhLabel;
using x2::presentation::ScenePoint;

constexpr std::string_view kMainMenu = "CMenuMain";
/* CMenuMain::onMouse: (x, z, _, message, wheel), ret 0x14. It tests the six
   retail rows' boxes and Quit's by name. */
constexpr std::uint32_t kOnMouse = 0x005c9320u;
constexpr std::uint32_t kButtonUp = 0x202u;

constexpr std::string_view kFifth = "label_option08";
constexpr std::string_view kSixth = "label_option09";
constexpr std::string_view kSixthFrame = "option09";
constexpr std::string_view kQuit = "debug_text";
/* A card's height and its text's drop below its middle in rows' pitches,
   and its depth behind the text, as the retail rows measure in the scene. */
constexpr float kCardHeight = 0.965F;
constexpr float kTextDrop = 0.035F;
constexpr float kCardDepth = 5.0F;
/* The main menu's hinges sit level with their rows. */
constexpr float kHingeDrop = 6.5F;
/* The line about a new version: this many rows' pitches right of Options, this
   long, and this much smaller than the rows' text. */
constexpr float kNewsGap = 0.35F;
constexpr float kNewsLength = 5.0F;
constexpr float kNewsScale = 0.8F;

float middle(const SceneBox &box) { return 0.5F * (box.bottom + box.top); }

/* The menu's plan switches a row it has no use for off, not hidden. */
bool absent(std::uint32_t row) {
  const std::uint8_t flags = RD8(row + item::kFlags);
  return (flags & x2::menu::kItemHidden) != 0u ||
         (flags & x2::menu::kItemEnabled) == 0u;
}

xmlb::Node *named(xmlb::Node &root, std::string_view name) {
  for (xmlb::Node &child : root.children) {
    if (child.name == "item" && child.get("name") == name) {
      return &child;
    }
  }
  return nullptr;
}

class SeventhRow {
public:
  bool draw(const CPU &cpu, std::uint32_t self) {
    const std::uint32_t menu = RD32(self + item::kMenu);
    x2::guest::GuestCall call(cpu);
    if (menu != menu_) {
      find(call, menu);
    }
    if (row_ == 0u || self != sixth_) {
      return row_ != 0u && self == row_;
    }
    menu_scene::Vectors vectors;
    if (!vectors) {
      return false;
    }
    const SceneBox fifth = item::box(fifth_);
    const SceneBox sixth = item::box(sixth_);
    const SceneBox frame = item::box(frame_);
    const float pitch = middle(fifth) - middle(sixth);
    draw_news(call, vectors, fifth, frame.right + kNewsGap * pitch, pitch);
    if (absent(row_)) {
      art_.hide(call);
      return false;
    }
    const float centre = middle(sixth) - pitch;
    const float half = 0.5F * kCardHeight * pitch;
    const SceneBox card{frame.left, centre - half, frame.right, centre + half};
    item::set_box(row_, card);
    const bool focused = RD32(menu + x2::menu::kMenuFocus) == row_;
    const float depth = static_cast<float>(
        static_cast<std::int16_t>(RD16(self + item::kDepth)));
    art_.show(call, vectors, card, depth + kCardDepth, focused);
    const float drop = kTextDrop * pitch;
    draw_text(call, vectors,
              {sixth.left, card.bottom - drop, card.right, card.top - drop},
              focused);
    return false;
  }

  void destroy(const CPU &cpu, std::uint32_t self) {
    if (row_ == 0u || self != row_) {
      return;
    }
    x2::guest::GuestCall call(cpu);
    art_.release(call);
    menu_ = row_ = 0u;
  }

  void put_away(const CPU &cpu) { destroy(cpu, row_); }

  /* True when the pointer message was over the row, which takes it. */
  bool pointer(const CPU &cpu, std::uint32_t menu, ScenePoint point,
               std::uint32_t message) {
    if (row_ == 0u || menu != menu_ || absent(row_) ||
        !item::box(row_).contains(point)) {
      return false;
    }
    if (RD32(menu + x2::menu::kMenuFocus) != row_) {
      x2::guest::GuestCall call(cpu);
      item::focus(call, menu, row_);
    } else if (message == kButtonUp) {
      x2::native::post_menu_action(x2::native::MenuAction::accept);
    }
    return true;
  }

private:
  void find(x2::guest::GuestCall &call, std::uint32_t menu) {
    menu_ = menu;
    row_ = item::named(call, menu, kMainMenuSeventhLabel);
    fifth_ = item::named(call, menu, kFifth);
    sixth_ = item::named(call, menu, kSixth);
    frame_ = item::named(call, menu, kSixthFrame);
    menu_scene::Vectors vectors;
    if (fifth_ == 0u || sixth_ == 0u || frame_ == 0u || !vectors) {
      row_ = 0u;
    }
    if (row_ != 0u) {
      art_.load(call, vectors, true, kHingeDrop);
    }
  }

  void draw_text(x2::guest::GuestCall &call, menu_scene::Vectors &vectors,
                 const SceneBox &area, bool focused) const {
    const std::uint32_t text = call.virtual_call(row_, item::kSlotText);
    if (text == 0u) {
      return;
    }
    const std::uint32_t colour =
        menu_scene::style_color(call, vectors, RD32(row_ + item::kStyle),
                                focused ? 1.0F : 0.0F, true, row_);
    x2::native::menu_text::fitted_line(
        call, sixth_, area, guest_memory_as<const char>(text), 1.0F,
        x2::native::menu_text::kAlignMiddle, colour);
  }

  /* Beside Options (`row`), where the new version is. */
  void draw_news(x2::guest::GuestCall &call, menu_scene::Vectors &vectors,
                 const SceneBox &row, float left, float pitch) const {
    x2::mods::mods_let_it_start();
    const std::string news = x2::native::game_update_news();
    if (news.empty()) {
      return;
    }
    const std::uint32_t colour = menu_scene::style_color(
        call, vectors, RD32(sixth_ + item::kStyle), 0.0F, true, sixth_);
    x2::native::menu_text::fitted_line(
        call, sixth_, {left, row.bottom, left + kNewsLength * pitch, row.top},
        news, kNewsScale, x2::native::menu_text::kAlignMiddle, colour);
  }

  std::uint32_t menu_ = 0u;
  std::uint32_t row_ = 0u;
  std::uint32_t fifth_ = 0u;
  std::uint32_t sixth_ = 0u;
  std::uint32_t frame_ = 0u;
  x2::native::OptionCard art_;
};

SeventhRow g_row;
X2_PUT_AWAY([](const CPU &cpu) { g_row.put_away(cpu); });

bool on_main_menu(std::uint32_t menu) {
  return std::string_view(x2::menu::classify_menu(
             RD32(menu), x2::native::guest_exe_base())) == kMainMenu;
}

} // namespace

std::optional<x2::native::xmlb::Node>
x2::native::derive_main_menu(const x2::native::xmlb::Node &retail,
                             std::string *why) {
  xmlb::Node root = retail;
  xmlb::Node *sixth = named(root, kSixth);
  xmlb::Node *quit = named(root, kQuit);
  if (root.get("type") != "MAIN_MENU" || sixth == nullptr || quit == nullptr ||
      sixth->get("down") != kQuit || quit->get("up") != kSixth) {
    *why = "no sixth row chained to Quit";
    return std::nullopt;
  }
  xmlb::Node seventh = *sixth;
  /* The sixth's focus art is its own frame's. */
  seventh.children.clear();
  seventh.set("name", kMainMenuSeventhLabel);
  seventh.set("up", kSixth);
  sixth->set("down", kMainMenuSeventhLabel);
  quit->set("up", kMainMenuSeventhLabel);
  root.children.push_back(std::move(seventh));
  return root;
}

bool x2::native::main_menu_row_draw(const CPU &cpu, std::uint32_t self) {
  return on_main_menu(RD32(self + item::kMenu)) && g_row.draw(cpu, self);
}

void x2::native::main_menu_row_destroy(const CPU &cpu, std::uint32_t self) {
  g_row.destroy(cpu, self);
}

extern "C" void x2_override_005c9320(CPU *cpu) {
  const std::uint32_t esp = cpu->reg[kX86pEsp];
  const ScenePoint point{
      static_cast<float>(static_cast<std::int32_t>(RD32(esp + 4u))),
      static_cast<float>(static_cast<std::int32_t>(RD32(esp + 8u)))};
  if (g_row.pointer(*cpu, cpu->reg[kX86pEcx], point, RD32(esp + 16u))) {
    cpu->reg[kX86pEax] &= ~0xffu;
    cpu->reg[kX86pEsp] += 4u + 20u;
    return;
  }
  x86_guest_body(cpu, "XMen2.exe", kOnMouse);
}

__attribute__((constructor)) static void x2_main_menu_row_register(void) {
  x86_register_override("XMen2.exe", kOnMouse, x2_override_005c9320);
}

/*
 * The bottom bar's prompts at a size that reads from a distance.
 *
 * Retail draws them at the menus' medium font, unlit: small, dark grey words
 * in a bar twice their height. The port draws them kPromptScale as large, as
 * far as the item's box holds them, in the style's lit colour
 * (docs/issues/0279).
 */
#include "footer_text.hpp"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "menu_item_memory.hpp"
#include "menu_text.hpp"
#include "retail_menu_model.hpp"
#include "x86rt_native.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace {

namespace item = x2::native::menu_item;
namespace menu_text = x2::native::menu_text;

constexpr std::uint32_t kTextDraw = 0x005c61d0u;
/* thiscall(box, x, z, w, h, scale, align, colour, text, -1), z the bottom. */
constexpr std::uint32_t kTextLine = 0x005eecf0u;
constexpr std::uint32_t kScaleArgument = 5u * 4u;
constexpr std::uint32_t kTextArgument = 8u * 4u;
constexpr std::uint32_t kLit = 0x98u;
/* The style mark before a label's words: the grey of the menus' notes. */
constexpr std::string_view kGreyMark = "~05";
constexpr std::string_view kToken = "$MENU_";
constexpr float kPromptScale = 1.7F;

/* The scale of the line being drawn; 1 outside a prompt's draw. */
float g_scale = 1.0F;

float prompt_scale(x2::guest::GuestCall &call, std::uint32_t self,
                   std::string_view text) {
  const std::uint32_t box = RD32(self + item::kTextBox);
  const x2::guest::GuestBlock out(menu_text::kLineBytes);
  if (box == 0u || !out) {
    return 1.0F;
  }
  const float words = menu_text::width(call, box, out.address(), text, 1.0F);
  const auto room = static_cast<float>(
      static_cast<std::int16_t>(RD16(self + item::kBoxWidth)));
  return words > 0.0F ? std::clamp(room / words, 1.0F, kPromptScale) : 1.0F;
}

} // namespace

void x2::native::footer_text_draw(CPU *cpu, std::uint32_t self) {
  x2::guest::GuestCall call(*cpu);
  const std::uint32_t at = call.virtual_call(self, item::kSlotText);
  const std::string text =
      at == 0u ? std::string()
               : std::string(guest::guest_string(at, menu_text::kLineBytes));
  if (text.find(kToken) == std::string::npos) {
    x86_guest_body(cpu, "XMen2.exe", kTextDraw);
    return;
  }
  const std::uint8_t flags = RD8(self + item::kFlags);
  const std::uint32_t lit = RD32(self + kLit);
  WR8(self + item::kFlags,
      static_cast<std::uint8_t>(flags | x2::menu::kItemFocusLit));
  WR32(self + kLit, guest::float_bits(1.0F));
  g_scale = prompt_scale(call, self, text);
  x86_guest_body(cpu, "XMen2.exe", kTextDraw);
  g_scale = 1.0F;
  WR32(self + kLit, lit);
  WR8(self + item::kFlags,
      static_cast<std::uint8_t>(
          (RD8(self + item::kFlags) & ~x2::menu::kItemFocusLit) |
          (flags & x2::menu::kItemFocusLit)));
}

extern "C" void x2_override_005eecf0(CPU *cpu) {
  if (g_scale != 1.0F) {
    const std::uint32_t argument = cpu->reg[kX86pEsp] + kTextArgument;
    const std::uint32_t text = RD32(argument);
    WR32(cpu->reg[kX86pEsp] + kScaleArgument, x2::guest::float_bits(g_scale));
    if (x2::guest::guest_string(text).starts_with(kGreyMark)) {
      WR32(argument, text + static_cast<std::uint32_t>(kGreyMark.size()));
    }
  }
  x86_guest_body(cpu, "XMen2.exe", kTextLine);
}

__attribute__((constructor)) static void x2_footer_text_register(void) {
  x86_register_override("XMen2.exe", kTextLine, x2_override_005eecf0);
}

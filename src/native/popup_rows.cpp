#include "popup_rows.hpp"

#include "../input/popup_row_spacing.hpp"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "popup_dialog.hpp"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <cmath>
#include <string_view>

namespace {

namespace exe = x2::symbols::xmen2;
namespace popup = x2::native::popup;

/* The font manager's text height (width, text, scale, 0, 1). */
constexpr std::uint32_t kTextHeight = 0x38u;
/* Where the popup's draw comes back to from an entry's line. */
constexpr std::uint32_t kEntryLineReturn = 0x005eae75u;
/* ui/hud/dialog's lower edge at its retail placement (popup_touch.cpp), and
   its border. */
constexpr float kFrameBottom = 91.0F;
constexpr float kFrameBorder = 6.0F;
constexpr std::string_view kBlankLine = " ";

/* +0x4: the pointer moved or repeated since the popup's last update. */
constexpr std::uint32_t kPointerBusy = 0x4u;
constexpr std::uint32_t kButtonUp = 0x202u;

/* Added after each entry's line while the popup draws. */
float g_gap = 0.0F;

x2::input::PopupRows rows_of(const CPU &cpu, std::uint32_t self) {
  x2::input::PopupRows out;
  const std::uint32_t box = RD32(self + popup::kTextBox);
  const std::uint32_t page =
      self + popup::page_offset(
                 static_cast<std::int32_t>(RD32(self + popup::kCurrentPage)));
  if (box == 0u || (RD8(page + popup::kFlags) & popup::kOpen) == 0u) {
    return out;
  }
  x2::guest::GuestCall call(cpu);
  const std::uint32_t fonts =
      call.cdecl_call(x2::native::exe_linked(exe::FontMgr_Get));
  const auto width = static_cast<std::uint32_t>(
      static_cast<std::int16_t>(RD16(self + popup::kTextWidth)));
  /* The measure breaks its text in place, so it gets a copy. */
  const auto height = [&](std::string_view text) {
    const x2::guest::GuestText copy(text);
    if (!copy) {
      return 0.0F;
    }
    call.virtual_call(
        fonts, kTextHeight,
        {width, copy.address(), x2::guest::float_bits(1.0F), 0u, 1u});
    return static_cast<float>(call.x87_result());
  };
  out.line = height(kBlankLine);
  out.top =
      static_cast<float>(static_cast<std::int32_t>(RD32(box + popup::kBoxTop)));
  out.bottom = kFrameBottom + kFrameBorder + 0.5F * out.line;
  const std::string_view title =
      x2::guest::guest_string(page, popup::kTitleBytes);
  if (!title.empty()) {
    const float text = height(title);
    out.title = text + out.line;
    out.retail_title = std::trunc(text) + std::trunc(out.line);
  }
  const int first = static_cast<std::int8_t>(RD8(page + popup::kFirstShown));
  const int count = static_cast<std::int8_t>(RD8(page + popup::kEntryCount));
  const int shown = static_cast<std::int8_t>(RD8(page + popup::kVisible));
  for (int entry = first; entry < count && entry < first + shown; ++entry) {
    out.rows.push_back(height(x2::guest::guest_string(
        page + popup::kEntries +
            static_cast<std::uint32_t>(entry) * popup::kEntryBytes,
        popup::kEntryBytes)));
  }
  return out;
}

} // namespace

void x2::native::popup_rows_draw(CPU *cpu) {
  g_gap = rows_of(*cpu, cpu->reg[kX86pEcx]).gap();
  x86_guest_body(cpu, "XMen2.exe", exe::PopupDialog_Draw);
  g_gap = 0.0F;
}

void x2::native::popup_rows_pointer(CPU *cpu) {
  const std::uint32_t z = cpu->reg[kX86pEsp] + 8u;
  const auto at = static_cast<float>(static_cast<std::int32_t>(RD32(z)));
  const float retail = rows_of(*cpu, cpu->reg[kX86pEcx]).retail_z(at);
  WR32(z, static_cast<std::uint32_t>(
              static_cast<std::int32_t>(std::lround(retail))));
  /* A button held for a fifth of a second repeats each frame, and the game
     then drops its release: a slow click would do nothing. The release still
     has to be on the entry that was pressed. */
  if (RD32(cpu->reg[kX86pEsp] + 16u) == kButtonUp) {
    WR8(cpu->reg[kX86pEcx] + kPointerBusy, 0u);
  }
  x86_guest_body(cpu, "XMen2.exe", exe::PopupDialog_OnMouse);
}

/* CTextBox's line: draws it at the pen and moves the pen below it. */
extern "C" void x2_override_004552f0(CPU *cpu) {
  const std::uint32_t box = cpu->reg[kX86pEcx];
  const bool entry =
      g_gap > 0.0F &&
      RD32(cpu->reg[kX86pEsp]) == x2::native::exe_linked(kEntryLineReturn);
  x86_guest_body(cpu, "XMen2.exe", exe::TextBox_AddLine);
  if (entry) {
    WRF32(box + popup::kBoxPen, RDF32(box + popup::kBoxPen) + g_gap);
  }
}

__attribute__((constructor)) static void x2_popup_rows_register(void) {
  x86_register_override("XMen2.exe", exe::TextBox_AddLine,
                        x2_override_004552f0);
}

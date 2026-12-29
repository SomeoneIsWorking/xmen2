/*
 * The team menu's party on a controller: A opens the selected hero's details.
 *
 * Retail opens them with Y ($MENU_OTHER) and leaves A without a meaning there,
 * except while a team is being chosen, where A replaces a hero. A stands for Y
 * outside that screen, and the bottom bar names A while a pad is in use; Y
 * still works (docs/issues/0279).
 */
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "menu_action.hpp"
#include "menu_item_memory.hpp"
#include "player_input.h"
#include "touch_runtime.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace {

using x2::native::exe_linked;

/* thiscall(menu): the party's buttons; al set when one was taken. */
constexpr std::uint32_t kPartyButtons = 0x005de220u;
constexpr std::uint32_t kMenuManager = 0x005d8920u;
constexpr std::uint32_t kPressedMask = 0x140u;
constexpr std::uint32_t kMenuPlayer = 0x006f3920u;
/* Bit 2 while a team is being chosen. */
constexpr std::uint32_t kTeamFlags = 0x008b134cu;
constexpr std::uint32_t kChoosingTeam = 0x4u;
/* The menu's footer table: thiscall(menu + 0x2f4, slot, text), then the menu
   shows it on its desctext items. */
constexpr std::uint32_t kFooterTable = 0x2f4u;
constexpr std::uint32_t kSetFooter = 0x005bc6b0u;
constexpr std::uint32_t kShowFooters = 0x68u;
constexpr std::uint32_t kDetailsSlot = 3u;
constexpr std::string_view kDetailsItem = "desctext4";
constexpr std::string_view kOther = "$MENU_OTHER";
constexpr std::string_view kAccept = "$MENU_ACCEPT";
constexpr std::string_view kFooterMark = "~05";
constexpr std::uint32_t kLabelBytes = 128u;

bool pressed(std::uint32_t mask, x2::native::MenuAction action) {
  return ((mask >> static_cast<std::uint32_t>(action)) & 1u) != 0u;
}

void put(const x2::guest::GuestBlock &out, std::string_view text) {
  const auto length = static_cast<std::uint32_t>(text.size());
  guest_memory_write(out.address(), text.data(), length);
  WR8(out.address() + length, 0u);
}

/* Names Details' button for the device in use. */
void name_details(x2::guest::GuestCall &call, std::uint32_t menu, bool pad) {
  namespace item = x2::native::menu_item;
  const x2::guest::GuestBlock out(kLabelBytes);
  if (!out) {
    return;
  }
  put(out, kDetailsItem);
  const std::uint32_t footer =
      call.thiscall(x2::native::guest_exe_base() + item::kItemByNameRva, menu,
                    {out.address()});
  const std::uint32_t text =
      footer == 0u ? 0u : call.virtual_call(footer, item::kSlotText);
  if (text == 0u) {
    return;
  }
  std::string label(x2::guest::guest_string(text, kLabelBytes));
  const std::string_view from = pad ? kOther : kAccept;
  const std::size_t at = label.find(from);
  if (at == std::string::npos || label.size() + kAccept.size() >= kLabelBytes) {
    return;
  }
  label.replace(at, from.size(), pad ? kAccept : kOther);
  if (label.starts_with(kFooterMark)) {
    label.erase(0u, kFooterMark.size()); // the table puts its own before it
  }
  put(out, label);
  call.thiscall(exe_linked(kSetFooter), menu + kFooterTable,
                {kDetailsSlot, out.address()});
  call.virtual_call(menu, kShowFooters);
}

} // namespace

extern "C" void x2_override_005de220(CPU *cpu) {
  using x2::native::MenuAction;
  const std::uint32_t menu = cpu->reg[kX86pEcx];
  const bool party = (RD8(exe_linked(kTeamFlags)) & kChoosingTeam) == 0u;
  if (party) {
    x2::guest::GuestCall call(*cpu);
    const std::uint32_t manager = call.cdecl_call(exe_linked(kMenuManager));
    const std::uint32_t mask = call.virtual_call(manager, kPressedMask);
    if (pressed(mask, MenuAction::accept) && !pressed(mask, MenuAction::ok) &&
        !pressed(mask, MenuAction::other)) {
      x2::native::post_menu_action(MenuAction::other);
    }
    const bool pad = x2::input::touch_runtime_active() == 0 &&
                     x2::input::player_input_uses_gamepad(
                         RD32(exe_linked(kMenuPlayer))) != 0;
    name_details(call, menu, pad);
  }
  x86_guest_body(cpu, "XMen2.exe", kPartyButtons);
}

__attribute__((constructor)) static void x2_team_party_buttons_register(void) {
  x86_register_override("XMen2.exe", kPartyButtons, x2_override_005de220);
}

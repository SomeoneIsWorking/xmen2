#include "popup_question.hpp"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "popup_dialog.hpp"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <cstdint>

namespace x2::native::popup_question {
namespace {

/* The popup's first page, which the game's own questions use. */
constexpr std::uint32_t kPage = 0u;

std::uint32_t dialog(x2::guest::GuestCall &call) {
  const std::uint32_t exe = guest_exe_base();
  return exe != 0u ? call.cdecl_call(exe + popup::kManagerRva) : 0u;
}

/* The game owner (FUN_0046dce0) holds the level still while it is told to;
   closing the last popup lets it go on. */
constexpr std::uint32_t kGameOwnerRva = 0x0006dce0u;
constexpr std::uint32_t kHoldLevelSlot = 0x7cu;

/* The entry that was lit when a popup last closed, which empties its page. */
int g_chosen = -1;

} // namespace

bool any_up(const CPU &cpu) {
  x2::guest::GuestCall call(cpu);
  const std::uint32_t self = dialog(call);
  return self != 0u &&
         (call.virtual_call(self, popup::kIsUpSlot) & 0xffu) != 0u;
}

bool open(const CPU &cpu, std::string_view title,
          std::span<const std::string> entries) {
  x2::guest::GuestCall call(cpu);
  const std::uint32_t self = dialog(call);
  if (self == 0u || (call.virtual_call(self, popup::kIsUpSlot) & 0xffu) != 0u) {
    return false;
  }
  call.virtual_call(self, popup::kBeginSlot, {kPage});
  call.virtual_call(self, popup::kTitleSlot,
                    {x2::guest::GuestText(title).address()});
  for (const std::string &entry : entries) {
    /* Text, no scripts; choosing it closes the popup; enabled. */
    call.virtual_call(
        self, popup::kEntrySlot,
        {x2::guest::GuestText(entry).address(), 0u, 0u, 1u, 0u, 0u});
  }
  call.virtual_call(self, popup::kBackSlot, {0u});
  call.virtual_call(self, popup::kShowSlot);
  if (const std::uint32_t game =
          call.cdecl_call(guest_exe_base() + kGameOwnerRva);
      game != 0u) {
    call.virtual_call(game, kHoldLevelSlot, {1u});
  }
  return true;
}

int selected(const CPU &cpu) {
  x2::guest::GuestCall call(cpu);
  const std::uint32_t self = dialog(call);
  return self == 0u
             ? -1
             : static_cast<std::int8_t>(RD8(
                   self + popup::page_offset(static_cast<std::int32_t>(kPage)) +
                   popup::kSelected));
}

void focus(const CPU &cpu, int entry) {
  x2::guest::GuestCall call(cpu);
  if (const std::uint32_t self = dialog(call); self != 0u) {
    call.virtual_call(self, popup::kFocusSlot,
                      {static_cast<std::uint32_t>(entry)});
  }
}

void close(const CPU &cpu) {
  x2::guest::GuestCall call(cpu);
  if (const std::uint32_t self = dialog(call); self != 0u) {
    call.virtual_call(self, popup::kCloseSlot);
  }
}

int chosen() { return g_chosen; }

} // namespace x2::native::popup_question

extern "C" void x2_override_005eb930(CPU *cpu) {
  /* The game closes a popup that is no longer up as well, which does nothing.
   */
  if (x2::native::popup_question::any_up(*cpu)) {
    x2::native::popup_question::g_chosen =
        x2::native::popup_question::selected(*cpu);
  }
  x86_guest_body(cpu, "XMen2.exe", x2::symbols::xmen2::PopupDialog_Close);
}

__attribute__((constructor)) static void x2_popup_question_register(void) {
  x86_register_override("XMen2.exe", x2::symbols::xmen2::PopupDialog_Close,
                        x2_override_005eb930);
}

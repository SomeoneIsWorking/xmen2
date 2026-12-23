#include "team_hero_back.hpp"

#include "guest_call.hpp"
#include "guest_modules.h"
#include "menu_action.hpp"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

namespace x2::native {
namespace {

constexpr std::uint32_t kMode = 0x18d8u;
constexpr std::uint32_t kStats = 2u;
constexpr std::uint32_t kGear = 4u;
constexpr std::uint32_t kAi = 5u;
constexpr std::uint32_t kPressedActions = 0x140u;

bool lt_is_free(std::uint32_t mode) {
  return mode == kStats || mode == kGear || mode == kAi;
}

} // namespace

void team_hero_back(const X86pCpu &cpu, std::uint32_t menu) {
  if (!lt_is_free(RD32(menu + kMode))) {
    return;
  }
  guest::GuestCall call(cpu);
  const std::uint32_t manager =
      call.thiscall(exe_linked(symbols::xmen2::MenuMgr_Get), 0u);
  if (manager == 0u) {
    return;
  }
  const std::uint32_t pressed = call.virtual_call(manager, kPressedActions);
  /* LT's action, by its use on the skills tab. */
  constexpr auto kLt = static_cast<std::uint32_t>(MenuAction::details);
  if (((pressed >> kLt) & 1u) != 0u) {
    post_menu_action(MenuAction::prev);
  }
}

} // namespace x2::native

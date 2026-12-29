/*
 * X on a controller uses, grabs and picks up as before, and attacks when there
 * is nothing to do that to (docs/plans/0280).
 *
 * The title turns the Use button into a move in two steps. A move that chains
 * on "guard" leads to `guarddecide`, whose start (ch_guard_decide) looks at
 * the hero's use target, then for an enemy to grab or an object to lift ahead,
 * and starts that move; with none it does nothing, or swings the weak
 * `grabfallback` at an enemy the hero cannot grab. The first attack of the
 * hero's own style replaces both. A move with no such chain, a punch in a
 * combination for one, takes no notice of the button, so there it stands for
 * Attack.
 */
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "player_input.h"
#include "touch_runtime.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <cstdint>
#include <string_view>

namespace {

using x2::native::exe_linked;

/* thiscall(handler, hero, _, node): ch_guard_decide's start. */
constexpr std::uint32_t kDecide = 0x004ec090u;
/* thiscall(handler, hero, command): the move the pressed buttons chain to. */
constexpr std::uint32_t kChooseMove = 0x004fce50u;

/* thiscall(hero, action): the move the hero's own chains to, or 0. */
constexpr std::uint32_t kChain = 0x00427c80u;
/* thiscall(hero, name handle *): the hero's move of that name, or 0. */
constexpr std::uint32_t kMoveNamed = 0x00427ca0u;
/* thiscall(hero, move, 1): starts a move. */
constexpr std::uint32_t kStartMove = 0x0042c340u;
/* thiscall(out handle *, text). */
constexpr std::uint32_t kNameHandle = 0x0041b120u;
/* thiscall(handle *): al set while it names a live entity. */
constexpr std::uint32_t kHandleLives = 0x004654d0u;

constexpr std::uint32_t kPlayer = 0x3d4u;
constexpr std::uint32_t kFlags = 0x3d8u;
constexpr std::uint32_t kFlying = 0x4u;
constexpr std::uint32_t kMove = 0x378u;
constexpr std::uint32_t kUseTarget = 0x774u;

/* A move's vtable slot giving the name an action chains to. */
constexpr std::uint32_t kSlotChainName = 0x118u;
constexpr std::uint32_t kActionAttack = 1u;
constexpr std::uint32_t kActionGuard = 3u;
constexpr std::uint32_t kActionFallback = 0x1au;

/* The command: the buttons held, then those pressed. */
constexpr std::uint32_t kPressed = 4u;
constexpr std::uint32_t kAttackBit = 1u << 4u;
constexpr std::uint32_t kPowersBit = 1u << 7u;
constexpr std::uint32_t kUseBit = 1u << 8u;

constexpr std::string_view kFirstAttack = "attacklight1";

/* A hero a player steers with a controller, on the ground. Touch has an
   attack button of its own beside Use. */
bool attacks_with_use(std::uint32_t hero) {
  const std::uint32_t player = RD32(hero + kPlayer);
  return player < 4u && (RD8(hero + kFlags) & kFlying) == 0u &&
         x2::input::touch_runtime_active() == 0 &&
         x2::input::player_input_uses_gamepad(player) != 0;
}

bool has_use_target(x2::guest::GuestCall &call, std::uint32_t hero) {
  return RD32(hero + kUseTarget) != 0u &&
         (call.thiscall(exe_linked(kHandleLives), hero + kUseTarget) & 0xffu) !=
             0u;
}

void start_first_attack(x2::guest::GuestCall &call, std::uint32_t hero) {
  const x2::guest::GuestBlock out(4u + kFirstAttack.size() + 1u);
  if (!out) {
    return;
  }
  const std::uint32_t text = out.address() + 4u;
  guest_memory_write(text, kFirstAttack.data(), kFirstAttack.size());
  WR8(text + static_cast<std::uint32_t>(kFirstAttack.size()), 0u);
  call.thiscall(exe_linked(kNameHandle), out.address(), {text});
  const std::uint32_t attack =
      call.thiscall(exe_linked(kMoveNamed), hero, {out.address()});
  if (attack != 0u) {
    call.thiscall(exe_linked(kStartMove), hero, {attack, 1u});
  }
}

} // namespace

extern "C" void x2_override_004ec090(CPU *cpu) {
  const std::uint32_t hero = RD32(cpu->reg[kX86pEsp] + 4u);
  x2::guest::GuestCall call(*cpu);
  const bool attacks = attacks_with_use(hero) && !has_use_target(call, hero);
  const std::uint32_t before = RD32(hero + kMove);
  x86_guest_body(cpu, "XMen2.exe", kDecide);
  if (!attacks || before == 0u) {
    return;
  }
  const std::uint32_t chosen = RD32(hero + kMove);
  const std::uint32_t fallback = call.thiscall(
      exe_linked(kMoveNamed), hero,
      {call.virtual_call(before, kSlotChainName, {kActionFallback})});
  if (chosen == before || chosen == fallback) {
    start_first_attack(call, hero);
  }
}

extern "C" void x2_override_004fce50(CPU *cpu) {
  const std::uint32_t hero = RD32(cpu->reg[kX86pEsp] + 4u);
  const std::uint32_t command = RD32(cpu->reg[kX86pEsp] + 8u);
  const std::uint32_t pressed = RD32(command + kPressed);
  if ((pressed & kUseBit) != 0u && (RD32(command) & kPowersBit) == 0u &&
      attacks_with_use(hero)) {
    x2::guest::GuestCall call(*cpu);
    if (call.thiscall(exe_linked(kChain), hero, {kActionGuard}) == 0u &&
        call.thiscall(exe_linked(kChain), hero, {kActionAttack}) != 0u) {
      WR32(command + kPressed, (pressed & ~kUseBit) | kAttackBit);
    }
  }
  x86_guest_body(cpu, "XMen2.exe", kChooseMove);
}

__attribute__((constructor)) static void x2_use_button_attack_register(void) {
  x86_register_override("XMen2.exe", kDecide, x2_override_004ec090);
  x86_register_override("XMen2.exe", kChooseMove, x2_override_004fce50);
}

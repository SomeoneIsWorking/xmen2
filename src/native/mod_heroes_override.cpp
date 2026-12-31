/* The game's list of heroes with those the mods add (mod_session.hpp). */
#include "guest_body.h"
#include "guest_call.hpp"
#include "mod_heroes.hpp"
#include "mod_session.hpp"
#include "more_heroes.hpp"
#include "saved_added_heroes.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "xmen2_symbols.hpp"

#include <cstdint>
#include <utility>

namespace {

namespace exe = x2::symbols::xmen2;

/* The table's vfuncs that read the lists of characters and that empty it. */
constexpr std::uint32_t kFill = 0x0u;
constexpr std::uint32_t kEmpty = 0x4u;

/* The save being loaded was preceded by a reset. */
bool g_reset = false;

/* The game fills the table only once a run. When a mod's hero came or went,
   it is filled anew before a game is started or loaded, the party being gone
   by then. */
void refill(const CPU *cpu) {
  if (!x2::mods::mods_game_begins()) {
    return;
  }
  const std::uint32_t table = cpu->reg[kX86pEcx];
  x2::guest::GuestCall call(*cpu);
  call.virtual_call(table, kEmpty);
  call.virtual_call(table, kFill);
}

} // namespace

/* Puts the table back as it was filled, when a game is started or left. */
extern "C" void x2_override_00448960(CPU *cpu) {
  refill(cpu);
  x2::native::forget_heroes_of_the_save();
  x86_guest_body(cpu, "XMen2.exe", exe::CharacterTable_Reset);
}

namespace x2::mods {

/* A load from within a level resets nothing before, and the heroes of the
   level left are still in the table. */
void reset_for_load(const CPU *cpu) {
  if (mods_wait()) {
    x2::guest::GuestCall(*cpu).cdecl_call(exe::Game_Reset);
    g_reset = true;
  }
}

void control_after_load(const CPU *cpu) {
  if (!std::exchange(g_reset, false) || RD32(exe::g_controlledHeroes) != 0u) {
    return;
  }
  x2::guest::GuestCall call(*cpu);
  call.thiscall(exe::Players_StartSingle, call.cdecl_call(exe::Players_Get));
  x2_log_info("MODS: the party has its player again: hero %08x.\n",
              RD32(exe::g_controlledHeroes));
}

} // namespace x2::mods

/* Whether something is unlocked: always, for an added hero. Nothing in the
   story unlocks them, and a save made so holds nothing of the mod's. */
extern "C" void x2_override_0048f770(CPU *cpu) {
  const std::uint32_t esp = cpu->reg[kX86pEsp];
  const int id = static_cast<int>(RD32(esp + 4u));
  if (!x2::mods::mod_hero_unlocked(id) && !x2::native::is_more_hero(id)) {
    x86_guest_body(cpu, "XMen2.exe", exe::Unlocks_IsUnlocked);
    return;
  }
  cpu->reg[kX86pEax] = 1u;
  /* __thiscall, one argument. */
  cpu->reg[kX86pEsp] = esp + 8u;
}

__attribute__((constructor)) static void x2_mod_heroes_register(void) {
  x86_register_override("XMen2.exe", exe::CharacterTable_Reset,
                        x2_override_00448960);
  x86_register_override("XMen2.exe", exe::Unlocks_IsUnlocked,
                        x2_override_0048f770);
}

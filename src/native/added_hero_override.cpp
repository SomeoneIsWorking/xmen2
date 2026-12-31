/* An added hero in a save that was made without the mod (added_hero.hpp). */
#include "../mods/added_hero.hpp"
#include "guest_body.h"
#include "guest_call.hpp"
#include "mod_session.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "xmen2_symbols.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace {

namespace exe = x2::symbols::xmen2;
namespace mods = x2::mods;

/* The table's vfunc that gives the record of the hero at a place. */
constexpr std::uint32_t kRecordAt = 0x74u;
/* The table's copies of what the heroes were filled with. */
constexpr std::uint32_t kCopies = 0xd588u;
constexpr std::uint32_t kCopyBytes = 0x160u;
constexpr std::uint32_t kCopyNumbers = 0x4u;
constexpr std::uint32_t kCopyPowers = 0x100u;
/* The list's heroes have the places 1 to 21. */
constexpr int kHeroes = 21;
/* A record. */
constexpr std::uint32_t kNumbers = 0x8u;
constexpr std::uint32_t kLevel = 0x1cu;
constexpr std::uint32_t kSkills = 0xbcu;
constexpr std::uint32_t kStats = 0xc0u;
constexpr std::uint32_t kExperience = 0x38u;
constexpr std::uint32_t kPowers = 0xc4u;
constexpr std::uint32_t kPowerBytes = 0x15u;
constexpr std::uint32_t kPowerButtons = 4u;

mods::HeroNumbers numbers_at(std::uint32_t address) {
  mods::HeroNumbers numbers{};
  std::memcpy(numbers.data(), guest_memory_pointer(address), numbers.size());
  return numbers;
}

/* What the game gives every hero outside the team; the least any has. */
std::uint32_t common_experience(x2::guest::GuestCall &call, std::uint32_t table,
                                int added) {
  std::uint32_t least = UINT32_MAX;
  for (int id = 1; id <= kHeroes; ++id) {
    const std::uint32_t hero =
        id == added ? 0u
                    : call.virtual_call(table, kRecordAt,
                                        {static_cast<std::uint32_t>(id)});
    const std::uint32_t stats = hero != 0u ? RD32(hero + kStats) : 0u;
    if (stats != 0u) {
      least = std::min(least, RD32(stats + kExperience));
    }
  }
  return least == UINT32_MAX ? 0u : least;
}

void give_own_values(const CPU &cpu, std::uint32_t table, int added) {
  x2::guest::GuestCall call(cpu);
  const std::uint32_t hero =
      call.virtual_call(table, kRecordAt, {static_cast<std::uint32_t>(added)});
  const std::uint32_t copy =
      table + kCopies + static_cast<std::uint32_t>(added) * kCopyBytes;
  if (hero == 0u || RD32(hero + kStats) == 0u) {
    return;
  }
  const mods::HeroNumbers saved = numbers_at(hero + kNumbers);
  const mods::HeroNumbers own = numbers_at(copy + kCopyNumbers);
  const mods::HeroInSave held =
      mods::hero_in_save(saved, own, RD8(hero + kLevel), RD32(hero + kSkills));
  if (held == mods::HeroInSave::Own) {
    return;
  }
  const std::uint32_t experience = RD32(RD32(hero + kStats) + kExperience);
  if (held == mods::HeroInSave::StandIn) {
    call.thiscall(exe::Stats_ReadCopy, hero, {copy});
  } else {
    const mods::HeroNumbers now = mods::from_own_numbers(saved, own);
    std::memcpy(guest_memory_pointer(hero + kNumbers), now.data(), now.size());
    for (std::uint32_t button = 0; button < kPowerButtons; ++button) {
      const std::uint32_t at = button * kPowerBytes;
      char *power = guest_memory_as<char>(hero + kPowers + at);
      if (mods::stand_ins_power({power, strnlen(power, kPowerBytes)})) {
        std::memcpy(power, guest_memory_pointer(copy + kCopyPowers + at),
                    kPowerBytes);
      }
    }
  }
  WR32(RD32(hero + kStats) + kExperience,
       std::max(experience, common_experience(call, table, added)));
  call.thiscall(exe::Stats_UpdateLevel, hero);
  x2_log_info("MODS: the save has no values of the added hero; the mod's "
              "count, at level %u.\n",
              static_cast<unsigned>(RD8(hero + kLevel)));
}

} // namespace

extern "C" void x2_override_0044b970(CPU *cpu) {
  const std::uint32_t table = cpu->reg[kX86pEcx];
  x86_guest_body(cpu, "XMen2.exe", exe::CharacterTable_ReadSave);
  if (const int added = mods::mod_hero_added(); added != 0) {
    give_own_values(*cpu, table, added);
  }
}

__attribute__((constructor)) static void x2_added_hero_register(void) {
  x86_register_override("XMen2.exe", exe::CharacterTable_ReadSave,
                        x2_override_0044b970);
}

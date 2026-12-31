#include "saved_added_heroes.hpp"
#include "kept_state.h"

#include "../mods/added_hero.hpp"
#include "../mods/mod_layout.hpp"
#include "../mods/saved_heroes.hpp"
#include "../save/save_trace_runtime.h"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "mod_session.hpp"
#include "more_heroes.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "xmen2_symbols.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace {

namespace exe = x2::symbols::xmen2;
namespace mods = x2::mods;
using x2::guest::GuestCall;
using x2::native::exe_linked;
using x2::native::MoreHero;

/* The table's vfunc that gives the record of the hero at a place. */
constexpr std::uint32_t kRecordAt = 0x74u;
/* The one that readies a hero, by name, for the values of a save. */
constexpr std::uint32_t kReady = 0xb4u;
/* How many names it has, and the ids of those unlocked, with their number. */
constexpr std::uint32_t kNameCount = 0xbba8u;
constexpr std::uint32_t kUnlocked = 0x11e84u;
constexpr std::uint32_t kUnlockedBytes = 600u;
constexpr std::uint32_t kUnlockedCount = 0x120d8u;
/* A save while it is written or read: its bytes, then where the next go. */
constexpr std::uint32_t kSaveBytes = 0x2fc00u;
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
constexpr std::uint32_t kName = 0x150u;
constexpr std::size_t kNameBytes = 0x20u;

mods::HeroNumbers numbers_at(std::uint32_t address) {
  mods::HeroNumbers numbers{};
  std::memcpy(numbers.data(), guest_memory_pointer(address), numbers.size());
  return numbers;
}

std::string name_of(const MoreHero &hero) {
  return std::string(x2::guest::guest_string(hero.record + kName, kNameBytes));
}

/* What the game gives every hero outside the team; the least any has. */
std::uint32_t common_experience(GuestCall &call, std::uint32_t table,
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

/* With `others`, what the save has in his place is surely not his. */
void give_own_values(const CPU &cpu, std::uint32_t table, const MoreHero &added,
                     bool others) {
  GuestCall call(cpu);
  const std::uint32_t hero = added.record;
  const std::uint32_t copy = added.copy;
  if (RD32(hero + kStats) == 0u) {
    return;
  }
  const mods::HeroNumbers saved = numbers_at(hero + kNumbers);
  const mods::HeroNumbers own = numbers_at(copy + kCopyNumbers);
  const mods::HeroInSave held =
      others ? mods::HeroInSave::StandIn
             : mods::hero_in_save(saved, own, RD8(hero + kLevel),
                                  RD32(hero + kSkills));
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
       std::max(experience, common_experience(call, table, added.id)));
  call.thiscall(exe::Stats_UpdateLevel, hero);
  x2_log_info("MODS: the save has no values of %s; the mod's count, at level "
              "%u.\n",
              name_of(added).c_str(),
              static_cast<unsigned>(RD8(hero + kLevel)));
}

/* Every hero of the mods, the one in the stand-in's place too. */
std::vector<MoreHero> added_heroes(const CPU &cpu, std::uint32_t table) {
  auto heroes = x2::native::more_heroes();
  if (const int added = mods::mod_hero_added(); added != 0) {
    const auto id = static_cast<std::uint32_t>(added);
    const std::uint32_t record =
        GuestCall(cpu).virtual_call(table, kRecordAt, {id});
    if (record != 0u) {
      heroes.insert(heroes.begin(),
                    {added, record, table + kCopies + id * kCopyBytes});
    }
  }
  return heroes;
}

/* The heroes of the last save who are not in the game now. */
std::vector<mods::SavedHero> g_kept;

void heroes_of_the_save_state(x2::kept::Stream &stream) {
  auto count = static_cast<std::uint32_t>(g_kept.size());
  stream.count(count);
  g_kept.resize(count);
  for (mods::SavedHero &hero : g_kept) {
    stream.text(hero.name);
    stream.list(hero.bytes);
    stream.value(hero.at);
  }
}
X2_KEEP_BY(heroes_of_the_save_state);

const mods::SavedHero *find(const std::vector<mods::SavedHero> &heroes,
                            const std::string &name) {
  const auto at = std::ranges::find(heroes, mods::small_letters(name),
                                    [](const mods::SavedHero &hero) {
                                      return mods::small_letters(hero.name);
                                    });
  return at == heroes.end() ? nullptr : &*at;
}

/* While it lives the game sees its own characters only, so a save holds what
   the original's would. */
class OnlyTheGames {
public:
  explicit OnlyTheGames(std::uint32_t table)
      : table_(table), names_(RD32(table + kNameCount)) {
    WR32(table + kNameCount, std::min(names_, x2::native::kSavedIds));
  }
  ~OnlyTheGames() { WR32(table_ + kNameCount, names_); }
  OnlyTheGames(const OnlyTheGames &) = delete;
  OnlyTheGames &operator=(const OnlyTheGames &) = delete;

private:
  std::uint32_t table_;
  std::uint32_t names_;
};

void write_table(CPU *cpu) {
  const std::uint32_t table = cpu->reg[kX86pEcx];
  const OnlyTheGames only(table);
  const auto *list = guest_memory_as<std::uint8_t>(table + kUnlocked);
  const std::vector<std::uint8_t> before(list, list + kUnlockedBytes);
  std::uint32_t left = 0u;
  for (std::uint32_t i = 0; i < RD32(table + kUnlockedCount); ++i) {
    const std::uint16_t id = RD16(table + kUnlocked + i * 2u);
    if (id < x2::native::kSavedIds) {
      WR16(table + kUnlocked + left++ * 2u, id);
    }
  }
  WR32(table + kUnlockedCount, left);
  x86_guest_body(cpu, "XMen2.exe", exe::CharacterTable_WriteSave);
  std::copy(before.begin(), before.end(),
            guest_memory_as<std::uint8_t>(table + kUnlocked));
}

void write_save(CPU *cpu) {
  const CPU before = *cpu;
  x2::save::save_trace_write_save(before);
  const std::uint32_t save = RD32(cpu->reg[kX86pEsp] + 4u);
  x86_guest_body(cpu, "XMen2.exe", exe::Game_WriteSave);
  const std::uint32_t table = RD32(exe_linked(exe::g_characterTable));
  const std::uint32_t end = RD32(save + kSaveBytes);
  std::vector<mods::SavedHero> heroes;
  for (const MoreHero &hero : added_heroes(before, table)) {
    /* The game writes him where the save goes on, and it is taken back. */
    GuestCall(before).thiscall(exe_linked(exe::Stats_WriteSave), hero.record,
                               {save});
    const auto *bytes = guest_memory_as<std::uint8_t>(end);
    heroes.push_back(
        {name_of(hero), {bytes, bytes + (RD32(save + kSaveBytes) - end)}, 0u});
    WR32(save + kSaveBytes, end);
  }
  for (const mods::SavedHero &hero : g_kept) {
    if (find(heroes, hero.name) == nullptr) {
      heroes.push_back(hero);
    }
  }
  const auto section = mods::heroes_section(
      {guest_memory_as<std::uint8_t>(save), end - save}, heroes);
  if (section.size() > save + kSaveBytes - end) {
    x2_log_error("MODS: the save has no room for its %zu added heroes.\n",
                 heroes.size());
    return;
  }
  std::copy(section.begin(), section.end(), guest_memory_as<std::uint8_t>(end));
  WR32(save + kSaveBytes, end + static_cast<std::uint32_t>(section.size()));
}

void read_table(CPU *cpu) {
  const CPU before = *cpu;
  const std::uint32_t table = cpu->reg[kX86pEcx];
  const std::uint32_t save = RD32(cpu->reg[kX86pEsp] + 4u);
  g_kept =
      mods::heroes_saved({guest_memory_as<std::uint8_t>(save), kSaveBytes});
  const bool told = !g_kept.empty();
  {
    const OnlyTheGames only(table);
    x86_guest_body(cpu, "XMen2.exe", exe::CharacterTable_ReadSave);
  }
  const std::uint32_t next = RD32(save + kSaveBytes);
  for (const MoreHero &hero : added_heroes(before, table)) {
    const bool more = hero.id >= static_cast<int>(x2::native::kSavedIds);
    if (more) {
      GuestCall(before).virtual_call(table, kReady, {hero.record + kName});
    }
    const mods::SavedHero *saved = find(g_kept, name_of(hero));
    if (saved == nullptr) {
      give_own_values(before, table, hero, more || told);
      continue;
    }
    WR32(save + kSaveBytes, save + static_cast<std::uint32_t>(saved->at));
    GuestCall(before).thiscall(exe_linked(exe::Stats_ReadSave), hero.record,
                               {save});
    WR32(save + kSaveBytes, next);
    g_kept.erase(g_kept.begin() + (saved - g_kept.data()));
  }
}

__attribute__((constructor)) void saved_added_heroes_register() {
  x86_register_override("XMen2.exe", exe::CharacterTable_WriteSave,
                        write_table);
  x86_register_override("XMen2.exe", exe::CharacterTable_ReadSave, read_table);
  x86_register_override("XMen2.exe", exe::Game_WriteSave, write_save);
}

} // namespace

namespace x2::native {

void forget_heroes_of_the_save() { g_kept.clear(); }

} // namespace x2::native

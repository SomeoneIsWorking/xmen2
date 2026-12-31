#include "more_heroes.hpp"
#include "kept_state.h"

#include "../mods/mod_layout.hpp"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "mod_session.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <string>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;
using guest::GuestCall;

constexpr const char *kModule = "XMen2.exe";
constexpr auto kMost = static_cast<std::uint32_t>(mods::kMostMoreHeroes);

/* The game's table. */
constexpr std::uint32_t kTableBytes = 0x12334u;
constexpr std::uint32_t kRecords = 0x4u;
constexpr std::uint32_t kRecordBytes = 0x4f8u;
constexpr std::uint32_t kGameRecords = 31u;
constexpr std::uint32_t kRecordHandles = 0x9aa4u;
constexpr std::uint32_t kRecordMask = 0x9b20u;
constexpr std::uint32_t kRecordShift = 0x9b24u;
constexpr std::uint32_t kNames = 0x9b28u;
constexpr std::uint32_t kNameBytes = 0x1cu;
constexpr std::uint32_t kNameHandle = 0x10u;
constexpr std::uint32_t kNameCount = 0xbba8u;
constexpr std::uint32_t kCopyBytes = 0x160u;
constexpr std::uint32_t kCopySetBytes = 0x1e44u;
constexpr std::uint32_t kCopySets = 2u;
constexpr std::uint32_t kCopyFlags = 0x11214u;
constexpr std::uint32_t kStatsUsed = 0x11860u;
constexpr std::uint32_t kPoolUsed = 0x648u;
constexpr std::uint32_t kPoolBytes = 0x64cu;
constexpr std::uint32_t kStatsPlaces = 22u;
constexpr std::uint32_t kStatsBytes = 0x44u;
constexpr std::uint32_t kHeroIds = 0x120dcu;
constexpr std::uint32_t kHeroCount = 0x12330u;
constexpr std::uint32_t kGameHeroes = 21u;
/* Its vfuncs. */
constexpr std::uint32_t kReadList = 0x10u;
constexpr std::uint32_t kHeroTotal = 0x48u;
constexpr std::uint32_t kHeroId = 0x4cu;
constexpr std::uint32_t kIsPlayable = 0x78u;
constexpr std::uint32_t kRecordAt = 0x74u;

/* What lies behind it. */
constexpr std::uint32_t kNameRoom = kSavedIds + 64u;
constexpr std::uint32_t kMoreNames = 0x12340u;
constexpr std::uint32_t kMoreStats = 0x14ac0u;
constexpr std::uint32_t kMoreCopies = 0x15110u;
constexpr std::uint32_t kPlaces = 0x18da0u;
constexpr std::uint32_t kPicker = 0x19350u;
constexpr std::uint32_t kPickerEntry = 0x14u;
constexpr std::uint32_t kPickerPlaces = kGameHeroes + kMost;
constexpr std::uint32_t kAllBytes =
    kRecords + (kMoreRecordFirst + kMost) * kRecordBytes;
static_assert(kMoreNames + kNameRoom * kNameBytes <= kMoreStats);
static_assert(kMoreStats + kPoolBytes <= kMoreCopies);
static_assert(kMost <= kStatsPlaces);
static_assert(kMoreCopies + kCopySets * kCopySetBytes <= kPlaces);
static_assert(kPlaces + kNameRoom * 4u <= kPicker);
static_assert(kPicker + kPickerPlaces * kPickerEntry <=
              kRecords + kMoreRecordFirst * kRecordBytes);
static_assert(kMoreRecordFirst + kMost <= kMoreRecordMask + 1u);
constexpr std::uint32_t kHandleShift = 7u;

/* The team menu's list of heroes, whose flags lie behind the game's own. */
constexpr std::uint32_t kGamePicker = 0x8b1010u;
constexpr std::uint32_t kGamePickerEnd = 0x8b11b4u;
constexpr std::uint32_t kPickerFlags = 0x1a4u;
constexpr std::uint32_t kPickerListed = 8u;
constexpr std::uint32_t kGamePlaces = 0xa6a800u;
constexpr std::uint32_t kRecordName = 0x150u;
constexpr std::uint32_t kRecordKind = 0x2a0u;
constexpr std::uint32_t kKindHero = 0x1du;

std::uint32_t g_table = 0u;
/* The records in use, and a number that makes every handle a new one. */
std::uint32_t g_records = 0u;
std::uint32_t g_round = 1u;
/* The table is being filled, and with the added heroes. */
bool g_filling = false;
bool g_adding = false;
/* The ids of the names the game's own index has no room for, and the last name
   looked for in vain while the table is filled. */
std::map<std::string, int, std::less<>> g_ids;
std::string g_missed;
X2_KEEP(g_table, g_records, g_round, g_filling, g_adding);

void more_ids_state(kept::Stream &stream) {
  auto count = static_cast<std::uint32_t>(g_ids.size());
  stream.count(count);
  std::vector<std::pair<std::string, int>> ids(g_ids.begin(), g_ids.end());
  ids.resize(count);
  for (auto &[name, id] : ids) {
    stream.text(name);
    stream.value(id);
  }
  g_ids = {ids.begin(), ids.end()};
}
X2_KEEP_BY(more_ids_state);

std::uint32_t argument(const CPU *cpu, std::uint32_t index = 0u) {
  return RD32(cpu->reg[kX86pEsp] + 4u + index * 4u);
}

/* Returns from a thiscall with `arguments` words. */
void answer(CPU *cpu, std::uint32_t value, std::uint32_t arguments) {
  cpu->reg[kX86pEax] = value;
  cpu->reg[kX86pEsp] += 4u + arguments * 4u;
}

std::uint32_t more_record(std::uint32_t index) {
  return g_table + kRecords + (kMoreRecordFirst + index) * kRecordBytes;
}

std::uint32_t copies(std::uint32_t set) {
  return g_table + kMoreCopies + set * kCopySetBytes;
}

bool is_original(std::uint32_t at, std::uint32_t original) {
  const std::uint32_t found = RD32(exe_linked(at));
  if (found != original) {
    x2_log_error("MODS: the game has 0x%x at 0x%08x, not the original's 0x%x\n",
                 found, at, original);
  }
  return found == original;
}

/* Every instruction with the address of a field of a name; they are all in the
   table's own code. */
bool move_names() {
  constexpr std::array<std::uint32_t, 9> kFields = {0x9b0cu, 0x9b28u, 0x9b2cu,
                                                    0x9b30u, 0x9b38u, 0x9b3du,
                                                    0x9b3eu, 0x9b40u, 0x9b5cu};
  constexpr std::size_t kUses = 52u;
  std::vector<std::uint32_t> uses;
  for (std::uint32_t at = exe::CharacterTable_ClearUnlocked;
       at < exe::CharacterTable_CodeEnd; ++at) {
    if (std::ranges::find(kFields, RD32(exe_linked(at))) != kFields.end()) {
      uses.push_back(exe_linked(at));
    }
  }
  if (uses.size() != kUses) {
    x2_log_error("MODS: %zu places in the game's code use the names of "
                 "characters, not the original's %zu\n",
                 uses.size(), kUses);
    return false;
  }
  for (const std::uint32_t at : uses) {
    WR32(at, RD32(at) - kNames + kMoreNames);
  }
  return true;
}

/* The two small tables outside, which move into the larger one: where the code
   has their address, and what that becomes. */
struct Place {
  std::uint32_t at;
  std::uint32_t original;
  std::uint32_t now;
};
constexpr std::uint32_t kPickerEnd = kPicker + kPickerPlaces * kPickerEntry;
constexpr std::array kMoved = {
    Place{exe::HeroPlaces_Written, kGamePlaces, kPlaces},
    Place{exe::HeroPlaces_Read, kGamePlaces, kPlaces},
    Place{exe::TeamMenu_UnlockFirst, kGamePicker, kPicker},
    Place{exe::TeamMenu_UnlockEnd, kGamePickerEnd, kPickerEnd},
    Place{exe::TeamMenu_ShowFirst, kGamePicker, kPicker},
    Place{exe::TeamMenu_ShowLeast, kGamePicker, kPicker},
    Place{exe::TeamMenu_ShowMost, kGamePickerEnd, kPickerEnd},
    Place{exe::TeamMenu_ShowEnd, kGamePickerEnd, kPickerEnd},
};

void construct(CPU *cpu) {
  g_table = cpu->reg[kX86pEcx];
  std::memset(guest_memory_pointer(g_table + kTableBytes), 0,
              kAllBytes - kTableBytes);
  x86_guest_body(cpu, kModule, exe::CharacterTable_Construct);
  WR32(g_table + kRecordMask, kMoreRecordMask);
  WR32(g_table + kRecordShift, kHandleShift);
  for (std::uint32_t i = 0; i < kGameRecords; ++i) {
    WR32(g_table + kRecordHandles + i * 4u, (1u << kHandleShift) | i);
  }
  GuestCall call(*cpu);
  call.thiscall(exe_linked(exe::HeroStatsPool_Init), g_table + kMoreStats);
  for (std::uint32_t set = 0; set < kCopySets; ++set) {
    call.thiscall(exe_linked(exe::HeroCopies_Construct), copies(set));
  }
  for (const Place &place : kMoved) {
    WR32(exe_linked(place.at), g_table + place.now);
  }
}

void new_record(CPU *cpu) {
  if (!g_adding || g_records == kMost) {
    x86_guest_body(cpu, kModule, exe::CharacterRecords_New);
    return;
  }
  const std::uint32_t index = g_records++;
  GuestCall(*cpu).cdecl_call(exe_linked(exe::CharacterRecord_Construct),
                             {more_record(index)});
  answer(cpu, (g_round << kHandleShift) | (kMoreRecordFirst + index), 0u);
}

/* A hero's skills: from the game's places, or, when they are full, from as many
   behind them. */
void new_stats(CPU *cpu) {
  const std::uint32_t table = cpu->reg[kX86pEcx];
  if ((argument(cpu) & 0xffu) == 0u ||
      RD32(table + kStatsUsed) != kStatsPlaces) {
    x86_guest_body(cpu, kModule, exe::CharacterTable_NewStats);
    return;
  }
  const std::uint32_t pool = table + kMoreStats;
  if (RD32(pool + kPoolUsed) == kStatsPlaces) {
    x2_log_error("MODS: the skills of all heroes are in use.\n");
    answer(cpu, 0u, 1u);
    return;
  }
  const std::uint32_t index =
      GuestCall(*cpu).thiscall(exe_linked(exe::HeroStatsPool_New), pool);
  answer(cpu, pool + index * kStatsBytes, 1u);
}

void free_stats(CPU *cpu) {
  const std::uint32_t pool = cpu->reg[kX86pEcx] + kMoreStats;
  const std::uint32_t stats = argument(cpu);
  if (stats < pool || stats >= pool + kStatsPlaces * kStatsBytes) {
    x86_guest_body(cpu, kModule, exe::CharacterTable_FreeStats);
    return;
  }
  GuestCall(*cpu).thiscall(exe_linked(exe::HeroStatsPool_Free), pool,
                           {(stats - pool) / kStatsBytes});
  answer(cpu, 1u, 1u);
}

void find_id(CPU *cpu) {
  const std::uint32_t name = argument(cpu);
  x86_guest_body(cpu, kModule, exe::CharacterTable_FindId);
  if ((cpu->reg[kX86pEax] & 0xffffu) != 0u || (g_ids.empty() && !g_filling)) {
    return;
  }
  const std::string wanted = mods::small_letters(guest::guest_string(name));
  if (const auto found = g_ids.find(wanted); found != g_ids.end()) {
    cpu->reg[kX86pEax] = static_cast<std::uint32_t>(found->second);
  } else if (g_filling) {
    g_missed = wanted;
  }
}

void insert_name(CPU *cpu) {
  const std::uint32_t id = RD16(argument(cpu, 1u));
  if (id < kSavedIds) {
    x86_guest_body(cpu, kModule, exe::CharacterNames_Insert);
    return;
  }
  g_ids[g_missed] = static_cast<int>(id);
  answer(cpu, 0u, 2u);
}

void keep_copies(const CPU &cpu, std::uint32_t set) {
  GuestCall call(cpu);
  std::uint32_t copy = copies(set);
  for (const MoreHero &hero : more_heroes()) {
    call.thiscall(exe_linked(exe::Stats_WriteCopy), hero.record, {copy});
    copy += kCopyBytes;
  }
}

void keep(CPU *cpu) {
  const std::uint32_t set = argument(cpu);
  if (set < kCopySets) {
    keep_copies(*cpu, set);
  }
  x86_guest_body(cpu, kModule, exe::CharacterTable_KeepCopies);
}

void restore(CPU *cpu) {
  const std::uint32_t set = argument(cpu);
  if (set < kCopySets && RD8(g_table + kCopyFlags + set) != 0u) {
    GuestCall call(*cpu);
    std::uint32_t copy = copies(set);
    for (const MoreHero &hero : more_heroes()) {
      call.thiscall(exe_linked(exe::Stats_ReadCopy), hero.record, {copy});
      copy += kCopyBytes;
    }
  }
  x86_guest_body(cpu, kModule, exe::CharacterTable_RestoreCopies);
}

void fill(CPU *cpu) {
  const CPU before = *cpu;
  g_filling = true;
  x86_guest_body(cpu, kModule, exe::CharacterTable_Fill);
  if (mods::mods_more_heroes() != 0u) {
    const guest::GuestText list("data/herostat.xmlb");
    g_adding = true;
    mods::mods_read_more_heroes(true);
    GuestCall(before).virtual_call(g_table, kReadList, {list.address(), 0u});
    mods::mods_read_more_heroes(false);
    g_adding = false;
    keep_copies(before, 0u);
    x2_log_info("MODS: %zu heroes behind the game's own, the first with the "
                "id %d.\n",
                more_heroes().size(),
                more_heroes().empty() ? 0 : more_heroes().front().id);
  }
  g_filling = false;
}

void empty(CPU *cpu) {
  GuestCall call(*cpu);
  const auto heroes = more_heroes();
  for (const MoreHero &hero : heroes) {
    WR32(g_table + kMoreNames +
             static_cast<std::uint32_t>(hero.id) * kNameBytes + kNameHandle,
         0u);
    call.virtual_call(hero.record, 0u, {0u});
    std::memset(guest_memory_pointer(hero.record), 0, kRecordBytes);
  }
  g_records = 0u;
  g_round = (g_round + 1u) & 0xffffffu;
  g_round += g_round == 0u ? 1u : 0u;
  x86_guest_body(cpu, kModule, exe::CharacterTable_Empty);
  g_ids.clear();
}

/* The names of all heroes to choose from, in the order of the menu. */
void list_heroes(CPU *cpu) {
  const std::uint32_t menu = cpu->reg[kX86pEcx];
  if ((RD8(menu + kPickerFlags) & kPickerListed) == 0u) {
    const std::uint32_t list = g_table + kPicker;
    std::memset(guest_memory_pointer(list), 0, kPickerPlaces * kPickerEntry);
    GuestCall call(*cpu);
    const std::uint32_t total = call.virtual_call(g_table, kHeroTotal);
    std::uint32_t listed = 0u;
    for (std::uint32_t i = 0; i < total && listed < kPickerPlaces; ++i) {
      const std::uint32_t id = call.virtual_call(g_table, kHeroId, {i});
      if ((call.virtual_call(g_table, kIsPlayable, {id}) & 0xffu) == 0u) {
        continue;
      }
      const std::uint32_t record = call.virtual_call(g_table, kRecordAt, {id});
      const auto name = guest::guest_string(record + kRecordName, kPickerEntry);
      if (RD32(record + kRecordKind) == kKindHero &&
          name.size() < kPickerEntry - 1u) {
        std::memcpy(guest_memory_pointer(list + listed * kPickerEntry),
                    name.data(), name.size());
        ++listed;
      }
    }
    call.cdecl_call(exe_linked(exe::Crt_qsort),
                    {list, kPickerPlaces, kPickerEntry,
                     exe_linked(exe::TeamMenu_CompareHeroes)});
    WR8(menu + kPickerFlags,
        static_cast<std::uint8_t>(RD8(menu + kPickerFlags) | kPickerListed));
  }
  answer(cpu, 0u, 0u);
}

__attribute__((constructor)) void more_heroes_register() {
  x86_register_override(kModule, exe::CharacterTable_Construct, construct);
  x86_register_override(kModule, exe::CharacterRecords_New, new_record);
  x86_register_override(kModule, exe::CharacterTable_NewStats, new_stats);
  x86_register_override(kModule, exe::CharacterTable_FreeStats, free_stats);
  x86_register_override(kModule, exe::CharacterTable_FindId, find_id);
  x86_register_override(kModule, exe::CharacterNames_Insert, insert_name);
  x86_register_override(kModule, exe::CharacterTable_KeepCopies, keep);
  x86_register_override(kModule, exe::CharacterTable_RestoreCopies, restore);
  x86_register_override(kModule, exe::CharacterTable_Fill, fill);
  x86_register_override(kModule, exe::CharacterTable_Empty, empty);
  x86_register_override(kModule, exe::TeamMenu_ListHeroes, list_heroes);
}

} // namespace

std::vector<MoreHero> more_heroes() {
  std::vector<MoreHero> heroes;
  if (g_table == 0u || g_records == 0u) {
    return heroes;
  }
  const std::uint32_t total = RD32(g_table + kHeroCount);
  for (std::uint32_t i = kGameHeroes; i < total; ++i) {
    const std::uint32_t id = RD16(g_table + kHeroIds + i * 2u);
    const std::uint32_t handle =
        RD32(g_table + kMoreNames + id * kNameBytes + kNameHandle);
    const std::uint32_t at = handle & kMoreRecordMask;
    if (at >= kMoreRecordFirst) {
      heroes.push_back({static_cast<int>(id),
                        more_record(at - kMoreRecordFirst),
                        copies(0u) + static_cast<std::uint32_t>(heroes.size()) *
                                         kCopyBytes});
    }
  }
  return heroes;
}

bool is_more_hero(int id) {
  return id >= static_cast<int>(kSavedIds) &&
         std::ranges::any_of(more_heroes(), [id](const MoreHero &hero) {
           return hero.id == id;
         });
}

bool more_heroes_install() {
  bool ok = is_original(exe::CharacterTable_Bytes, kTableBytes) &&
            is_original(exe::CharacterTable_NameLimit, kSavedIds);
  for (const Place &place : kMoved) {
    ok = ok && is_original(place.at, place.original);
  }
  if (!ok || !move_names()) {
    return false;
  }
  WR32(exe_linked(exe::CharacterTable_Bytes), kAllBytes);
  WR32(exe_linked(exe::CharacterTable_NameLimit), kNameRoom);
  return true;
}

} // namespace x2::native

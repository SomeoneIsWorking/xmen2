#include "saved_team.hpp"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_image_reader.hpp"
#include "guest_memory.h"
#include "guest_memory_view.hpp"
#include "guest_modules.h"
#include "map_memory.hpp"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <lucent/log_c.h>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;

/* The map manager's state, whether it holds a loaded save, and that save's four
   names (external/xmen2-decomp/docs/notes/boot.md). */
constexpr std::uint32_t kState = 0x3b0u;
constexpr std::uint32_t kFromSave = 0x1afd4u;
constexpr std::uint32_t kNames = 0x1ad68u + 0xa4u;
constexpr std::uint32_t kNameBytes = 0x20u;

/* `team_of_known_heroes` for the save the map at `map` has just read. */
void mend(std::uint32_t map) {
  if (!map_is_from_save(map)) {
    return;
  }
  const std::uint32_t state = RD32(map + kState);
  const LiveGuestMemory memory;
  GuestImageReader reader(memory, x86_module_base("XMen2.exe"));
  std::vector<HeroRecord> heroes;
  TeamNames saved;
  bool read = RetailHeroTable(reader).read(&heroes) && !heroes.empty();
  for (std::uint32_t i = 0; read && i < kTeamHeroes; ++i) {
    read =
        reader.c_string(state + kNames + i * kNameBytes, kNameBytes, &saved[i]);
  }
  if (!read) {
    lucent_log_error("save", "its team cannot be read at 0x%08x.",
                     reader.failed_address());
    return;
  }
  const TeamNames team = team_of_known_heroes(saved, heroes);
  for (std::uint32_t i = 0; i < kTeamHeroes; ++i) {
    if (team[i] == saved[i]) {
      continue;
    }
    lucent_log_info("save", "%s is in no list of heroes; %s takes the place.",
                    saved[i].c_str(),
                    team[i].empty() ? "nobody" : team[i].c_str());
    for (std::uint32_t at = 0; at < kNameBytes; ++at) {
      WR8(state + kNames + i * kNameBytes + at,
          at < team[i].size() ? static_cast<std::uint8_t>(team[i][at]) : 0u);
    }
  }
}

/* The map whose save is being read, or 0. */
std::uint32_t g_reading = 0u;

/* MapManager_ReadSave: the names read last are made the team, slot by slot. */
void read_save(CPU *cpu) {
  g_reading = cpu->reg[kX86pEcx];
  const std::uint32_t stream = RD32(cpu->reg[kX86pEsp] + 4u);
  const std::uint32_t from = map_memory_save_begins(stream);
  x86_guest_body(cpu, "XMen2.exe", exe::MapManager_ReadSave);
  map_memory_save_read(stream, from);
  g_reading = 0u;
}

/* GameOwner_SetTeamHero (slot, handle of the name). The first slot's name is
   already a handle here; the others' are taken after it. */
void set_team_hero(CPU *cpu) {
  const std::uint32_t esp = cpu->reg[kX86pEsp];
  if (g_reading != 0u && RD32(esp + 4u) == 0u) {
    mend(g_reading);
    guest::GuestCall call(*cpu);
    call.thiscall(exe_linked(exe::StringHandle_FromText), RD32(esp + 8u),
                  {RD32(g_reading + kState) + kNames});
  }
  x86_guest_body(cpu, "XMen2.exe", exe::GameOwner_SetTeamHero);
}

__attribute__((constructor)) void saved_team_register() {
  x86_register_override("XMen2.exe", exe::MapManager_ReadSave, read_save);
  x86_register_override("XMen2.exe", exe::GameOwner_SetTeamHero, set_team_hero);
}

} // namespace

bool map_is_from_save(std::uint32_t map) {
  const std::uint32_t state = RD32(map + kState);
  return state != 0u && RD8(state + kFromSave) != 0u;
}

} // namespace x2::native

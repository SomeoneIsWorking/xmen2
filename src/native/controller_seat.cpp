/*
 * Seating a player when no controller was used yet.
 *
 * The player manager seats a joining or hosting player on the controller that
 * was used last, else on any free one, which it looks for in the Alchemy
 * igControllerManager. The game never adds a controller to that list, so the
 * search faults (a tap on Join reaches it: it is no controller's press). The
 * manager's own table says which controllers are free, so the search is
 * answered from it. external/xmen2-decomp/docs/notes/co_op_participation.md,
 * "Seating a player".
 */
#include "guest_body.h"
#include "guest_memory.h"
#include "x2_log.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <algorithm>
#include <cstdint>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;

constexpr std::uint32_t kAnyController = 4;
constexpr std::uint32_t kNoController = 0xffffffffU;
constexpr std::uint32_t kTaken = 0x18; /* one byte per controller */
constexpr std::uint32_t kLocalControllers = 0x30;

std::uint32_t first_free_controller(std::uint32_t manager) {
  const std::uint32_t count =
      std::min(RD32(manager + kLocalControllers), kAnyController);
  for (std::uint32_t controller = 0; controller < count; ++controller) {
    if (RD8(manager + kTaken + controller) != 1) {
      return controller;
    }
  }
  return kNoController;
}

/* thiscall (player, controller), RET 8; a controller of 4 means any. */
void seat_player_override(CPU *cpu) {
  const std::uint32_t wanted = cpu->reg[kX86pEsp] + 8;
  if (static_cast<std::int32_t>(RD32(wanted)) >=
      static_cast<std::int32_t>(kAnyController)) {
    const std::uint32_t controller = first_free_controller(cpu->reg[kX86pEcx]);
    x2_log_info("players: no controller was used yet; player %u gets "
                "controller %d\n",
                RD32(wanted - 4), static_cast<int>(controller));
    WR32(wanted, controller);
  }
  x86_guest_body(cpu, "XMen2.exe", exe::PlayerManager_SeatController);
}

__attribute__((constructor)) void register_seat_player() {
  x86_register_override("XMen2.exe", exe::PlayerManager_SeatController,
                        seat_player_override);
}

} // namespace
} // namespace x2::native

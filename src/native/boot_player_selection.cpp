#include "boot_player_selection.h"
#include "guest_memory.h"
#include "x2_log.h"

#include "guest_modules.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <stdint.h>
#include <stdio.h>

namespace x2::native {

namespace {

enum {
  PAD_MANAGER_RVA = 0x00151ed0u,
  PAD_CURRENT_PLAYER = 0x34u,
  PAD_SET_CURRENT_PLAYER = 0x68u,
  LOCAL_PLAYER_COUNT = 4u
};

/* CPadManager, or 0. */
uint32_t pad_manager(const CPU *source) {
  const uint32_t base = x2::native::guest_exe_base();
  if (base == 0u) {
    return 0u;
  }
  CPU call = *source;
  x86_guest_call_args(&call, base + PAD_MANAGER_RVA, 0u);
  return call.reg[kX86pEax];
}

} // namespace

void load_player_select(CPU *source) {
  const uint32_t manager = pad_manager(source);
  if (manager != 0u &&
      RD32(manager + PAD_CURRENT_PLAYER) >= LOCAL_PLAYER_COUNT) {
    boot_player_select_primary(source, 0u);
  }
}

int boot_player_select_primary(CPU *source, unsigned primary_player) {
  CPU call;
  uint32_t manager;
  uint32_t setter;

  if (!source || primary_player >= LOCAL_PLAYER_COUNT)
    return 0;
  manager = pad_manager(source);
  if (!manager ||
      !guest_memory_try_read32(RD32(manager) + PAD_SET_CURRENT_PLAYER,
                               &setter) ||
      !setter)
    return 0;

  call = *source;
  call.reg[kX86pEsp] -= 4u;
  WR32(call.reg[kX86pEsp], primary_player);
  call.reg[kX86pEcx] = manager;
  x86_guest_call_args(&call, setter, 4u);
  if (RD32(manager + PAD_CURRENT_PLAYER) != primary_player) {
    x2_log_error("BOOT PLAYER: CPadManager rejected primary local "
                 "player %u.\n",
                 primary_player + 1u);
    return 0;
  }
  x2_log_error("BOOT PLAYER: title/menu presentation was bypassed; "
               "CPadManager selected primary local player %u through "
               "its retail setter.\n",
               primary_player + 1u);
  return 1;
}

} // namespace x2::native

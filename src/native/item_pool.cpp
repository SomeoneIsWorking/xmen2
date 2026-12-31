/* The game's pools of items and of their effects, with room for more. The game
   reaches each through its four functions only
   (external/xmen2-decomp/docs/notes/gear.md), so what they hold lives here and
   the places inside the game's own stay unused. */
#include "item_pool.hpp"
#include "kept_state.h"

#include "guest_call.hpp"
#include "guest_heap.h"
#include "guest_modules.h"
#include "handle_slots.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;
using guest::GuestCall;

constexpr const char *kModule = "XMen2.exe";

struct Pool {
  const char *what;
  std::uint32_t capacity;
  std::uint32_t bytes;
  std::uint32_t construct;
  /* Where the game's own object counts those in use, kept for whoever looks. */
  std::uint32_t used;
  HandleSlots slots{capacity};
  std::uint32_t storage = 0u;

  std::uint32_t at(std::uint32_t handle) {
    if (storage == 0u)
      storage = guest_malloc(capacity * bytes);
    return storage + slots.place(handle) * bytes;
  }
};

Pool g_items{"items", kItemPoolCapacity, 0x34u, exe::Item_Construct, 0x3854u};
Pool g_effects{"item effects", kItemEffectPoolCapacity, 0x14u,
               exe::ItemEffect_Construct, 0x239cu};

void pools_state(kept::Stream &stream) {
  for (Pool *pool : {&g_items, &g_effects}) {
    pool->slots.state(stream);
    stream.value(pool->storage);
  }
}
X2_KEEP_BY(pools_state);

std::uint32_t argument(const CPU *cpu) { return RD32(cpu->reg[kX86pEsp] + 4u); }

/* Returns from a thiscall with `arguments` words. */
void answer(CPU *cpu, std::uint32_t value, std::uint32_t arguments) {
  cpu->reg[kX86pEax] = value;
  cpu->reg[kX86pEsp] += 4u + arguments * 4u;
}

template <Pool &pool> void valid(CPU *cpu) {
  answer(cpu, pool.slots.valid(argument(cpu)) ? 1u : 0u, 1u);
}

template <Pool &pool> void address(CPU *cpu) {
  answer(cpu, pool.at(argument(cpu)), 1u);
}

template <Pool &pool> void give_back(CPU *cpu) {
  const std::uint32_t self = cpu->reg[kX86pEcx];
  pool.slots.give_back(argument(cpu));
  WR32(self + pool.used, pool.slots.used());
  answer(cpu, 0u, 1u);
}

template <Pool &pool> void take(CPU *cpu) {
  const std::uint32_t self = cpu->reg[kX86pEcx];
  const auto handle = pool.slots.take();
  if (!handle) {
    x2_log_error("%s: all %u are in use\n", pool.what, pool.capacity);
    answer(cpu, 0u, 0u);
    return;
  }
  WR32(self + pool.used, pool.slots.used());
  GuestCall(*cpu).thiscall(exe_linked(pool.construct), pool.at(*handle));
  answer(cpu, *handle, 0u);
}

__attribute__((constructor)) void item_pool_register() {
  x86_register_override(kModule, exe::ItemPool_Valid, valid<g_items>);
  x86_register_override(kModule, exe::ItemPool_Item, address<g_items>);
  x86_register_override(kModule, exe::ItemPool_Free, give_back<g_items>);
  x86_register_override(kModule, exe::ItemPool_New, take<g_items>);
  x86_register_override(kModule, exe::ItemEffectPool_Valid, valid<g_effects>);
  x86_register_override(kModule, exe::ItemEffectPool_Effect,
                        address<g_effects>);
  x86_register_override(kModule, exe::ItemEffectPool_Free,
                        give_back<g_effects>);
  x86_register_override(kModule, exe::ItemEffectPool_New, take<g_effects>);
}

} // namespace
} // namespace x2::native

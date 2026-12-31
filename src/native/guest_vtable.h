#pragma once

#include "guest_heap.h"
#include "guest_memory.h"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <cstdint>
#include <cstdlib>

namespace x2::native {

using GuestMethod = void (*)(CPU *);

/*
 * The table of methods of the port's own COM objects, in guest memory. It is
 * made the first time; a game that goes on has it already, and it is filled at
 * the same place. A method without a function gets `missing`, which reports it
 * by the name it is given as its context.
 */
template <std::uint32_t Count>
void guest_vtable_fill(std::uint32_t &table, const char *owner,
                       const GuestMethod (&methods)[Count],
                       const char *const (&names)[Count], GuestMethod missing) {
  if (!table && !(table = guest_malloc(Count * 4u))) {
    x2_log_error("%s: no guest memory for its table of methods\n", owner);
    std::abort();
  }
  for (std::uint32_t i = 0; i < Count; i++) {
    WR32(table + i * 4u,
         x86_native_callback(methods[i] ? methods[i] : missing, owner, names[i],
                             const_cast<char *>(names[i])));
  }
}

} // namespace x2::native

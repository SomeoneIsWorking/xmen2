/* A thread of a suspended game, on a new host thread. */
#pragma once

#include "threads_internal.h"
#include "x86rt.h"

#include <state_image.h>

#include <cstdint>

namespace x2::native {

struct GuestThreadPlace {
  int begun; /* 0: it had not run yet */
  X86pCpuImage cpu;
  uint64_t tsc;
  uint32_t outer_esp; /* where its first call returns to */
};

/* `t` goes on from `place`. False when there is no host thread for it. */
bool guest_thread_again(GuestThread *t, const GuestThreadPlace &place);

} // namespace x2::native

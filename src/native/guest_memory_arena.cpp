/* guest_memory_arena.cpp -- see guest_memory_arena.h. */
#include "guest_memory_arena.h"

#include "platform_mman.h"
#include "x2_log.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

namespace x2::native {

#if !GUEST_ARENA_WINDOW
/* Wide enough for every native body that walks guest memory by host pointer:
   none takes a step, or reaches from the address it was given, this far, so
   one that leaves the guest's space faults instead of reaching host memory. A
   whole number of pages on every host. */
static constexpr uint32_t kGuardBytes = 1u << 20;
/* The guest's first and last bytes that are never mapped: the 64 KB Win32 keeps
   from every program, and no larger than what a host lends below. */
static constexpr uint32_t kEdgeBytes = 1u << 16;
static_assert(kEdgeBytes <= kGuardBytes);
#endif

#if GUEST_ARENA_WINDOW
int guest_arena_acquire(GuestArena *arena) {
  /*
   * calloc, not malloc: the window is the guest's whole address space and the
   * game reads memory it has committed but not written. The allocator hands
   * back fresh program memory that is already zero, so this costs address
   * space rather than the 2.5 GB of pages it describes -- only the pages the
   * guest touches ever become real.
   */
  void *window = calloc((size_t)GUEST_SPACE_SIZE, 1u);
  if (!window) {
    x2_log_error("guest_memory: cannot reserve the %llu MB guest window; the "
                 "packed layout in guest_layout.h needs it contiguous\n",
                 (unsigned long long)(GUEST_SPACE_SIZE >> 20));
    errno = ENOMEM;
    return -1;
  }
  arena->base = (uintptr_t)window;
  arena->host_page_size = 0;
  arena->guard_above = 0;
  arena->edge_guard = 0;
  return 0;
}
#elif GUEST_ARENA_RESERVED
int guest_arena_acquire(GuestArena *arena) {
  long host_page_size = x2::native::page_size();
  if (host_page_size < GUEST_PAGE_SIZE ||
      (unsigned long)host_page_size > UINT32_MAX ||
      ((unsigned long)host_page_size & ((unsigned long)host_page_size - 1u))) {
    x2_log_error("guest_memory: unsupported host page size %ld; expected a "
                 "power-of-two multiple of the 4096-byte guest page\n",
                 host_page_size);
    errno = EINVAL;
    return -1;
  }
  /* The guards on both sides are part of the one reservation, so they are there
     whatever else the host has mapped. */
  void *reserved = x2::native::map_anonymous(
      NULL, kGuardBytes + (size_t)GUEST_SPACE_SIZE + kGuardBytes,
      x2::native::kProtNone);
  if (reserved == x2::native::kMapFailed) {
    x2_log_error("guest_memory: cannot reserve the 4 GB guest arena: %s\n",
                 strerror(errno));
    return -1;
  }
  arena->base = (uintptr_t)reserved + kGuardBytes;
  arena->host_page_size = (uint32_t)host_page_size;
  arena->guard_above = kGuardBytes;
  arena->edge_guard = kEdgeBytes;
  x2_log_error("guest_memory: reserved guest arena 0x%llx..0x%llx\n",
               (unsigned long long)arena->base,
               (unsigned long long)(arena->base + GUEST_SPACE_SIZE));
  return 0;
}
#else
/*
 * No access around 4 GB, at the top of the identity-mapped space and just above
 * it, so an access overrunning the top faults in the host like any unmapped
 * guest page. The bottom needs no mapping: every host keeps its first 64 KB
 * from programs, and an address below 0 is one no program holds. Returns
 * whether the guard is there; where the host already has something at 4 GB the
 * JIT keeps its checks, which is correct and slower, so the run says so.
 */
static bool map_guard_at_top(void) {
  constexpr size_t bytes = (size_t)kEdgeBytes + kGuardBytes;
  void *const want = (void *)(uintptr_t)(GUEST_SPACE_SIZE - kEdgeBytes);
  void *const guard =
      x2::native::map_anonymous(want, bytes, x2::native::kProtNone);
  if (guard == want)
    return true;
  if (guard != x2::native::kMapFailed)
    x2::native::unmap(guard, bytes);
  x2_log_info("guest_memory: no guard page could be placed at 4 GB; every "
              "translated guest access keeps its bounds check\n");
  return false;
}

int guest_arena_acquire(GuestArena *arena) {
  arena->base = 0;
  arena->host_page_size = 0;
  const bool guarded = map_guard_at_top();
  arena->guard_above = guarded ? kGuardBytes : 0;
  arena->edge_guard = guarded ? kEdgeBytes : 0;
  return 0;
}
#endif

} // namespace x2::native

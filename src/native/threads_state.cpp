/* The game's threads, written for a suspended game. The main thread is taken at
   a frame's start; see suspended_image.h. */
#include "kept_objects.h"
#include "threads_internal.h"

#include <algorithm>

namespace x2::native {

bool guest_threads_beside_main() {
  const GuestThread *threads = guest_thread_table();
  return std::any_of(
      threads, threads + MAX_THREADS + 1, [](const GuestThread &thread) {
        return thread.used && !thread.is_main && !thread.finished;
      });
}

void guest_threads_state(x2::kept::Stream &stream) {
  GuestThread *threads = guest_thread_table();
  if (!stream.loading() && guest_threads_beside_main())
    throw x2::kept::Error("Not during a movie.");
  for (int i = 0; i <= MAX_THREADS; i++) {
    GuestThread &thread = threads[i];
    const GuestThread own = thread;
    stream.raw(&thread, sizeof thread);
    if (stream.loading()) {
      thread.thread = own.thread;
      thread.depth = own.depth;
      thread.last_cross = nullptr;
    }
  }
}

} // namespace x2::native

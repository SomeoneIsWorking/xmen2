/* The game's threads, written for a suspended game. The main thread is taken at
   a frame's start; see suspended_game.cpp. */
#include "kept_objects.h"
#include "threads_internal.h"

#include <cstring>

namespace x2::native {

void guest_threads_state(x2::kept::Stream &stream) {
  GuestThread *threads = guest_thread_table();
  for (int i = 0; i <= MAX_THREADS; i++) {
    GuestThread &thread = threads[i];
    const GuestThread own = thread;
    if (!stream.loading() && thread.used && !thread.is_main &&
        !thread.finished) {
      throw x2::kept::Error("A movie is playing.");
    }
    stream.raw(&thread, sizeof thread);
    if (stream.loading()) {
      thread.thread = own.thread;
      thread.depth = own.depth;
      thread.last_cross = nullptr;
    }
  }
}

} // namespace x2::native

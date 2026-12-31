/* The game's handles, written for a suspended game and opened again. */
#include "kept_objects.h"
#include "kernel32_handles.h"
#include "threads_internal.h"

#include <fcntl.h>
#include <memory>
#include <string>
#include <unistd.h>

namespace x2::native {
namespace {

using x2::kept::Error;
using x2::kept::Stream;

/* A file or the file of a mapping. The standard streams have no path and are
   this process's own. */
void file_state(Handle &handle, Stream &stream) {
  if (!handle.dirpath[0]) {
    return;
  }
  int64_t at = stream.loading() ? 0 : lseek(handle.fd, 0, SEEK_CUR);
  stream.value(at);
  if (!stream.loading()) {
    return;
  }
  const int flags = handle.flags & ~(O_CREAT | O_EXCL | O_TRUNC);
  handle.fd = host_open(handle.dirpath, flags, 0);
  if (handle.fd < 0 || lseek(handle.fd, (off_t)at, SEEK_SET) < 0) {
    throw Error(std::string("A file the game was using is gone: ") +
                handle.dirpath);
  }
}

void thread_state(Handle &handle, Stream &stream) {
  GuestThread *threads = guest_thread_table();
  int32_t slot = -1;
  if (!stream.loading() && handle.thread_rec) {
    slot = (int32_t)(static_cast<GuestThread *>(handle.thread_rec) - threads);
  }
  stream.value(slot);
  if (slot < -1 || slot > MAX_THREADS) {
    throw Error("The suspended game's file is damaged.");
  }
  if (stream.loading()) {
    handle.thread_rec = slot < 0 ? nullptr : &threads[slot];
  }
}

} // namespace

void k32_handles_state(Stream &stream) {
  for (Handle *h = k32_handle_table(); h < k32_handle_table() + MAX_HANDLES;
       ++h) {
    stream.value(h->kind);
    if (!h->kind) {
      continue;
    }
    if (h->kind == H_FIND) {
      HostDirectory *open = h->dir;
      host_directory_state(open, stream);
      stream.raw(h, sizeof *h);
      h->dir = open;
      continue;
    }
    stream.raw(h, sizeof *h);
    if (h->kind == H_FILE || h->kind == H_MAP) {
      file_state(*h, stream);
    } else if (h->kind == H_THREAD) {
      thread_state(*h, stream);
    }
    if (stream.loading()) {
      h->waiters = 0;
    }
  }
}

} // namespace x2::native

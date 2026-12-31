/*
 * The guest addresses of this host's own functions, by order of first use:
 * number n lies at THUNK_BASE + n * 16. native_thunks.cpp gives them out, the
 * dispatcher (x86rt_native.cpp) runs them.
 */
#pragma once

#include "x86rt_native.h"

namespace x2::kept {
class Stream;
}

namespace x2::native {

struct NativeThunk {
  void (*stub)(struct X86pCpu *);
  const char *mod, *sym;
  void *ctx;
};

extern NativeThunk g_native_thunk[THUNK_MAX];
extern int g_native_thunk_count;

/*
 * The whole table, by name, for a suspended game: the addresses in its memory
 * keep their meaning. An import is found again here; a callback's address waits
 * for its owner to ask for it as it did the first time, by the same owner and
 * name. native_thunks_all_found is false, with a message, when one never was.
 */
void native_thunks_state(x2::kept::Stream &stream);
bool native_thunks_all_found();

} // namespace x2::native

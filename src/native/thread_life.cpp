/* How a guest thread begins, ends, and goes on in a new process. threads.cpp
   runs them. */
#include "thread_life.h"
#include "guest_clock.h"
#include "guest_memory.h"
#include "kept_state.h"
#include "kernel32_handles.h"
#include "threads.h"
#include "threads_internal.h"
#include "threads_memory.h"
#include "x2_log.h"
#include "x86_engine.h"
#include "x86_engine_intercept.h"
#include "x86_guest_call_stack.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "platform_threads.h"

#include <array>
#include <string.h>

/* Declared in x86rt.h and naturally separated by the host pthreads. */
extern __thread uint32_t g_fsbase, g_gsbase;

namespace x2::native {

static uint32_t g_next_tid = 1000;
X2_KEEP(g_next_tid);

static constexpr size_t kHostStackBytes = 8u * 1024u * 1024u;

/* On the thread itself, once it may run. */
static void own(GuestThread *t) {
  g_fsbase = t->tib;
  t->calls = x86_guest_calls();
}

static void finish(GuestThread *t) {
  t->finished = 1;
  t->calls = nullptr;
  guest_thread_counts().live.fetch_sub(1, std::memory_order_relaxed);
  t->state = TS_DONE;
  t->state_since = guest_clock_now_s();
  guest_thread_counts().exited++;
  k32_handle_thread_done(t);
  guest_cond_broadcast();
  guest_unlock();
}

static void ended(GuestThread *t, const CPU &cpu) {
  t->exit_code = cpu.reg[kX86pEax];
  engine_detach_thread();
  finish(t);
}

static int start_host_thread(GuestThread *t, void *(*body)(void *)) {
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, kHostStackBytes);
  const int result = pthread_create(&t->thread, &attr, body, t);
  pthread_attr_destroy(&attr);
  if (result == 0) {
    pthread_detach(t->thread);
    guest_thread_counts().live.fetch_add(1, std::memory_order_relaxed);
  }
  return result;
}

static void *thread_main(void *argument) {
  GuestThread *t = (GuestThread *)argument;
  CPU C;

  /* Waits here while it is suspended. */
  guest_thread_enter(t);
  /* Its own TIB, so this thread's SEH chain is its own. The sentinel is
     Win32's end-of-chain marker; a zero would look like a record at 0 to
     anything that walked it. */
  own(t);
  *(volatile uint32_t *)guest_memory_pointer(t->tib) = 0xFFFFFFFFu;

  cpu_reset(&C);
  /*
   * The argument sits at [ESP], and NOTHING is pushed above it.
   *
   * x86_guest_call pushes the return address itself -- that is the whole
   * point of it existing (see x86rt_native.cpp) -- so pushing a second one
   * here put the argument at [ESP+8] instead of [ESP+4], which is where a
   * `DWORD WINAPI proc(void *)` reads it from as [EBP+8]. Every thread
   * routine that used its parameter therefore got the sentinel 0xDEADBEEF
   * and dereferenced it: the crash was "SIGSEGV at 0xdeadbeef" with EAX
   * holding it, one instruction into a freshly started thread, and it only
   * showed up when the game finally started a thread that USES its
   * argument -- the ones that ignore it had been working all along.
   */
  C.reg[kX86pEsp] = t->stack_base + t->stack_bytes - 16u;
  WR32(C.reg[kX86pEsp], t->arg);
  x86_guest_call_args(&C, t->start, 4u);
  ended(t, C);
  return NULL;
}

/* By slot; read by the thread itself when it begins. */
static std::array<GuestThreadPlace, MAX_THREADS> g_place;

static void *go_on_main(void *argument) {
  auto *t = static_cast<GuestThread *>(argument);
  CPU C;
  cpu_reset(&C);
  guest_thread_enter(t);
  own(t);
  const GuestThreadPlace &place = g_place[t->slot];
  if (!x86p_cpu_image_load(&C, &place.cpu)) {
    x2_log_error("threads: tid %u could not go on.\n", t->tid);
    abort();
  }
  C.tsc = place.tsc;
  uint32_t at = C.eip;
  if (x86_engine_host_body_at(at, 0)) {
    /* It waited in a call of the host's, which is made anew. */
    const uint32_t back = RD32(C.reg[kX86pEsp]);
    x86_dispatch(&C, at);
    at = back;
  }
  engine_resume(at, &C, place.outer_esp);
  ended(t, C);
  return NULL;
}

bool guest_thread_again(GuestThread *t, const GuestThreadPlace &place) {
  g_place[t->slot] = place;
  return start_host_thread(t, place.begun ? go_on_main : thread_main) == 0;
}

} // namespace x2::native

using namespace x2::native;

uint32_t guest_thread_create(uint32_t start, uint32_t arg, uint32_t stack_bytes,
                             uint32_t *tid_out) {
  return guest_thread_create_ex(start, arg, stack_bytes, 0, tid_out);
}

uint32_t guest_thread_create_ex(uint32_t start, uint32_t arg,
                                uint32_t stack_bytes, int suspended,
                                uint32_t *tid_out) {
  GuestThread *t = NULL;
  GuestThread *table = guest_thread_table();
  int i, result;

  guest_thread_current_record();
  for (i = 0; i < MAX_THREADS; i++)
    if (!table[i].used) {
      t = &table[i];
      break;
    }
  if (!t) {
    x2_log_error("threads: all %d guest thread slots are live. This is "
                 "a fixed table, not a leak report -- raise MAX_THREADS "
                 "in src/native/threads.cpp.\n",
                 MAX_THREADS);
    return 0;
  }
  memset(t, 0, sizeof *t);
  t->slot = i;
  if (!guest_thread_memory_alloc(t, stack_bytes))
    return 0;
  t->used = 1;
  /* Stamped at creation, not at the first state change: a thread that has
     not run yet reported its age as the process uptime -- 8,989 seconds on
     a 130-second run, which is the instrument lying rather than the thread
     being stuck. */
  t->state = TS_NEW;
  t->state_since = guest_clock_now_s();
  t->suspended = suspended;
  t->start = start;
  t->arg = arg;
  t->tid = g_next_tid++;
  t->handle = k32_handle_for_thread(t);
  if (!t->handle) {
    t->used = 0;
    return 0;
  }

  result = start_host_thread(t, thread_main);
  if (result != 0) {
    x2_log_error("threads: pthread_create failed (%s); the guest is "
                 "told the thread could not be created.\n",
                 strerror(result));
    t->used = 0;
    guest_thread_memory_free(t);
    return 0;
  }

  /* The creator still holds the guest mutex, so the pthread cannot enter
     translated code before CreateThread has returned its handle. */
  guest_thread_counts().created++;
  if (tid_out)
    *tid_out = t->tid;
  if (guest_thread_counts().created == 1)
    x2_log_info("threads: the first GUEST THREAD exists (start 0x%08x, "
                "%u-byte guest stack, 8 MB host stack). Guest pthreads are "
                "serialized by one mutex and wait on condition variables -- "
                "see src/native/threads.cpp.\n",
                start, t->stack_bytes);
  return t->handle;
}

void guest_thread_exit(uint32_t code) {
  auto *t = static_cast<GuestThread *>(guest_thread_current_record());
  if (t->is_main) {
    x2_log_error("threads: _endthreadex on the MAIN thread, which Win32 "
                 "does not allow and this host cannot honour -- the main "
                 "thread is the process.\n");
    return;
  }
  t->exit_code = code;
  finish(t);
  pthread_exit(NULL);
}

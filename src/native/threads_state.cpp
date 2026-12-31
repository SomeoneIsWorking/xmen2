/* The game's threads, written for a suspended game. The main thread is taken at
   a frame's start; see suspended_image.h. The others run only beside a film;
   each waits for the guest lock, between two pieces of guest code or in a call
   that waits, which is made anew. */
#include "kept_objects.h"
#include "thread_life.h"
#include "threads.h"
#include "threads_internal.h"
#include "x2_log.h"
#include "x86_engine_intercept.h"
#include "x86_guest_call_stack.h"
#include "x86rt_native.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace x2::native {
namespace {

using x2::kept::Error;

bool beside_main(const GuestThread &thread) {
  return thread.used && !thread.is_main && !thread.finished;
}

bool ends_with(std::string_view name, std::string_view end) {
  return name.size() >= end.size() &&
         name.substr(name.size() - end.size()) == end;
}

/* Calls that change nothing until their wait is over. */
bool only_waits(std::string_view call) {
  constexpr std::array<std::string_view, 4> kWaits = {
      "Sleep", "WaitForSingleObject", "WaitForMultipleObjects",
      "EnterCriticalSection"};
  return std::any_of(
      kWaits.begin(), kWaits.end(),
      [call](std::string_view wait) { return ends_with(call, wait); });
}

GuestThreadPlace place_of(const GuestThread &thread) {
  GuestThreadPlace place = {};
  const X86GuestCallFrame *top = thread.calls ? *thread.calls : nullptr;
  if (!top) {
    return place;
  }
  CPU cpu = *top->cpu;
  const char *call = nullptr;
  if (x86_engine_host_body_at(cpu.eip, 0)) {
    const char *module = nullptr;
    call = x86_is_thunk(cpu.eip) ? x86_thunk_name(cpu.eip, &module)
                                 : x86_native_name_at(cpu.eip);
    call = call ? call : "a host call";
  }
  if (call && thread.state == TS_SUSPENDED &&
      ends_with(call, "SuspendThread")) {
    /* It suspended itself: the call is over once it is resumed. */
    cpu.reg[kX86pEax] = static_cast<uint32_t>(thread.suspended - 1);
    cpu.eip = RD32(cpu.reg[kX86pEsp]);
    cpu.reg[kX86pEsp] += 8u;
    call = nullptr;
  }
  if (top->previous || (call && !only_waits(call)) ||
      !x86p_cpu_image_save(&place.cpu, &cpu)) {
    x2_log_info("suspended game: thread %u stands in %s\n", thread.tid,
                call ? call : "a nested call");
    throw Error("The game is in the middle of something.");
  }
  place.begun = 1;
  place.tsc = cpu.tsc;
  place.outer_esp = top->entry_esp;
  return place;
}

/* Of the threads read back, until they go on. */
std::array<GuestThreadPlace, MAX_THREADS + 1> g_place;

} // namespace

void guest_threads_state(x2::kept::Stream &stream) {
  GuestThread *threads = guest_thread_table();
  for (int i = 0; i <= MAX_THREADS; i++) {
    GuestThread &thread = threads[i];
    const GuestThread own = thread;
    stream.raw(&thread, sizeof thread);
    if (stream.loading()) {
      thread.thread = own.thread;
      thread.depth = thread.is_main ? own.depth : 0;
      thread.last_cross = nullptr;
      thread.calls = nullptr;
    }
    if (beside_main(thread)) {
      GuestThreadPlace place = {};
      if (!stream.loading()) {
        place = place_of(thread);
      }
      stream.value(place);
      g_place[i] = place;
    }
  }
}

void guest_threads_go_on() {
  GuestThread *threads = guest_thread_table();
  for (int i = 0; i < MAX_THREADS; i++) {
    if (beside_main(threads[i]) &&
        !guest_thread_again(&threads[i], g_place[i])) {
      throw Error("The game's threads could not be made again.");
    }
  }
}

} // namespace x2::native

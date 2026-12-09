/*
 * The guest lock's VOLUNTARY release, delivered as a promise rather than a
 * race.
 *
 * threads.cpp serializes guest execution under one mutex and yields it at the
 * quantum and at Sleep(0). The release used to be `unlock; sched_yield; lock`
 * with the lock's trylock fast path -- measured (issue #149) to hand the lock
 * back to its releaser instead of to the thread it had just woken, because
 * Emscripten's sched_yield() is explicitly not a yield on a worker and a
 * worker woken from a futex cannot win a compare-exchange against a thread
 * that is already running. Waiters therefore advanced only when the holder
 * parked for real, which is the 178-361 ms per `WaitForSingleObject` that
 * made the browser's menu phase unplayable.
 *
 * So a yield here is a promise: the releasing thread does not re-take the
 * lock until somebody else has taken a turn. The wait is bounded, because
 * the waiter count it acts on is a snapshot -- if the waiter it saw has
 * vanished, the next real acquirer or the slice expiry releases it.
 */
#include "threads_yield.h"

#include "guest_clock.h"
#include "threads.h"
#include "threads_sync.h"

#include "platform_posix.h"
#include <atomic>

#define YIELD_SLICE_MS 10

namespace x2::native {

/* Any thread newly acquiring the guest lock advances this; a yielding thread
   waits for it to move under it. */
static std::atomic<unsigned long> g_acquires;
static std::atomic<unsigned long> g_yielders;
static std::atomic<unsigned long> g_yield_parks;
static std::atomic<unsigned long> g_yield_worst_ms;
static std::atomic<unsigned long> g_park_signalled, g_park_timed_out;
static WaitMutex g_yield_lock;
static WaitCond g_yield_cond;

void guest_yield_turn(void) {
  unsigned long epoch = g_acquires.load(std::memory_order_relaxed);
  int parked = 0;
  double t0 = 0.0;

  guest_unlock();
  if (g_acquires.load(std::memory_order_relaxed) != epoch)
    goto relock; /* someone took a turn while we were releasing */

  g_yield_lock.lock();
  if (scheduler_has_waiter()) {
    g_yielders.fetch_add(1);
    t0 = guest_clock_now_s();
    while (g_acquires.load(std::memory_order_relaxed) == epoch &&
           scheduler_has_waiter()) {
      parked = 1;
      g_yield_cond.timed_wait_us(g_yield_lock,
                                 (uint64_t)YIELD_SLICE_MS * 1000u);
    }
    g_yielders.fetch_sub(1);
  }
  g_yield_lock.unlock();

relock:
  if (parked) {
    unsigned long ms = (unsigned long)((guest_clock_now_s() - t0) * 1000.0);
    g_yield_parks.fetch_add(1);
    if (ms > g_yield_worst_ms.load())
      g_yield_worst_ms.store(ms); /* diagnostic; racing is fine */
  }
  guest_lock();
}

void guest_yield_turn_taken(void) {
  g_acquires.fetch_add(1);
  if (g_yielders.load() == 0)
    return;
  g_yield_lock.lock();
  g_yield_cond.broadcast();
  g_yield_lock.unlock();
}

void guest_yield_note_park(int timed_out) {
  (timed_out ? g_park_timed_out : g_park_signalled).fetch_add(1);
}

void guest_yield_counts(unsigned long *handoffs, unsigned long *worst_ms,
                        unsigned long *parks_signalled,
                        unsigned long *parks_timed_out) {
  if (handoffs)
    *handoffs = g_yield_parks.load();
  if (worst_ms)
    *worst_ms = g_yield_worst_ms.load();
  if (parks_signalled)
    *parks_signalled = g_park_signalled.load();
  if (parks_timed_out)
    *parks_timed_out = g_park_timed_out.load();
}

} // namespace x2::native

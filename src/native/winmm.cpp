#include "kept_state.h"
#include "x2_log.h"
/*
 * WINMM -- the four multimedia-timer entry points libCriMovie imports.
 *
 * Two of them are implementable here and two are not, and the split is the
 * point: timeBeginPeriod/timeEndPeriod ASK for a scheduling resolution, and
 * timeSetEvent/timeKillEvent RUN GUEST CODE on a timer thread. The first pair
 * has an honest answer on this host; the second would need a second thread
 * executing guest bodies, which this runtime does not have, and there is
 * no way to fake a callback that never fires.
 */
#include "guest_clock.h"
#include "igvk_ark.h"
#include "stdcall_import.h"
#include "winmm.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
/* mmsystem.h needs windows.h first. */
#include <mmsystem.h>
#endif

#ifndef TIMERR_NOERROR
#define TIMERR_NOERROR 0u
#endif

#if defined(_WIN32)
namespace {

struct Win32TimerPeriodState {
  static constexpr int kMaxGuestPeriods = 16;
  struct Entry {
    UINT period = 0;
    unsigned count = 0;
  };
  bool host_active = false;
  Entry guest[kMaxGuestPeriods] = {};

  Win32TimerPeriodState() {
    if (::timeBeginPeriod(1u) == TIMERR_NOERROR)
      host_active = true;
  }

  ~Win32TimerPeriodState() {
    for (int i = 0; i < kMaxGuestPeriods; ++i) {
      while (guest[i].count > 0) {
        ::timeEndPeriod(guest[i].period);
        --guest[i].count;
      }
    }
    if (host_active) {
      ::timeEndPeriod(1u);
      host_active = false;
    }
  }

  MMRESULT guest_begin(UINT period) {
    int slot = -1;
    for (int i = 0; i < kMaxGuestPeriods; ++i) {
      if (guest[i].count > 0 && guest[i].period == period) {
        slot = i;
        break;
      }
      if (guest[i].count == 0 && slot < 0)
        slot = i;
    }
    if (slot < 0)
      return TIMERR_NOCANDO;
    MMRESULT res = ::timeBeginPeriod(period);
    if (res == TIMERR_NOERROR) {
      guest[slot].period = period;
      ++guest[slot].count;
    }
    return res;
  }

  MMRESULT guest_end(UINT period) {
    for (int i = 0; i < kMaxGuestPeriods; ++i) {
      if (guest[i].count > 0 && guest[i].period == period) {
        --guest[i].count;
        return ::timeEndPeriod(period);
      }
    }
    return TIMERR_NOCANDO;
  }
};

Win32TimerPeriodState g_win32_timer_period;

} // namespace
#endif

/*
 * timeBeginPeriod(uPeriod) / timeEndPeriod(uPeriod)
 *
 * On Windows these raise and lower the SYSTEM timer resolution, because the
 * default there is ~15.6 ms and both 60 fps pacing waits and media playback
 * otherwise quantize onto ~15.6-18 ms boundaries. Win32 builds raise the
 * process timer resolution to 1 ms for the run via g_win32_timer_period and
 * forward guest calls to Win32 timeBeginPeriod/timeEndPeriod (refcounted so
 * unmatched guest calls cannot drop the host's 1 ms request). POSIX hosts
 * already schedule at nanosecond resolution, so the request is granted as a
 * no-op there.
 */
static void imp_WINMM_timeBeginPeriod_(CPU *C) {
  static int said;
  uint32_t period = A(0);
#if defined(_WIN32)
  MMRESULT res = g_win32_timer_period.guest_begin((UINT)period);
  if (!said++) {
    if (res == TIMERR_NOERROR)
      x2_log_info("winmm: timeBeginPeriod(%u ms) -- granted via Win32 "
                  "timeBeginPeriod.\n",
                  period);
    else
      x2_log_error("winmm: timeBeginPeriod(%u ms) -- Win32 returned %u.\n",
                   period, (unsigned)res);
  }
  ret_std(C, (uint32_t)res, 1);
#else
  if (!said++)
    x2_log_info("winmm: timeBeginPeriod(%u ms) -- granted. This host's timers "
                "are nanosecond-resolution already, so there is nothing to "
                "raise.\n",
                period);
  ret_std(C, TIMERR_NOERROR, 1);
#endif
}

static void imp_WINMM_timeEndPeriod_(CPU *C) {
#if defined(_WIN32)
  MMRESULT res = g_win32_timer_period.guest_end((UINT)A(0));
  ret_std(C, (uint32_t)res, 1);
#else
  ret_std(C, TIMERR_NOERROR, 1);
#endif
}

void imp_WINMM_timeBeginPeriod(CPU *C) { imp_WINMM_timeBeginPeriod_(C); }
void imp_WINMM_timeEndPeriod(CPU *C) { imp_WINMM_timeEndPeriod_(C); }

/* ---- the multimedia timers --------------------------------------------
 *
 * timeSetEvent(delay, resolution, proc, user, flags) runs a GUEST callback on
 * a timer thread. This runtime executes guest bodies on ONE thread and
 * the CPU state is a plain struct passed down by pointer, so a second thread
 * entering a body would race the register file itself. A real timer thread is
 * therefore not a five-line implementation -- it is a threading model, and it
 * is issue #42's option 2.
 *
 * This is option 1: the callbacks are DEFERRED and run on the guest's own
 * thread, from the pump below, which the host calls at points the guest
 * reaches anyway (asking the time, sleeping). No thread, no race.
 *
 * WHAT IS DIFFERENT FROM WINDOWS, said out loud because it is the whole
 * trade: the resolution is the POLL INTERVAL, not the millisecond that was
 * asked for. A callback is late by however long the guest goes without
 * reaching a pump point, and one that the guest never reaches at all never
 * fires. That is reported at exit rather than left to be discovered.
 *
 * The two shortcuts this replaces were both worse than stopping: a fake timer
 * id means the callback never fires while the caller believes it has a timer,
 * and returning failure sends libCriMovie down an error path for a reason that
 * has nothing to do with the movie.
 */
#define MAX_TIMERS 16
#ifndef TIME_ONESHOT
#define TIME_ONESHOT 0x0000u
#endif
#ifndef TIME_PERIODIC
#define TIME_PERIODIC 0x0001u
#endif
#define TIME_CALLBACK_TYPE_MASK 0x0030u /* 0 = function, 0x10/0x20 = event */

static struct {
  int used, periodic;
  uint32_t proc, user, delay_ms;
  double due;
  unsigned long fired;
} g_timer[MAX_TIMERS];
static unsigned long g_pumps, g_fires, g_late_ms_total;
static int g_pumping;
X2_KEEP(g_timer);

static void fire(int i) {
  /* void CALLBACK TimeProc(UINT id, UINT msg, DWORD user,
                            DWORD dw1, DWORD dw2) */
  uint32_t args[5] = {(uint32_t)(i + 1), 0, g_timer[i].user, 0, 0};
  if (!g_timer[i].periodic)
    g_timer[i].used = 0;
  g_timer[i].fired++;
  g_fires++;
  g_pumping = 1;
  ark_call_stdcall(g_timer[i].proc, args, 5);
  g_pumping = 0;
}

/*
 * A film's timer re-arms itself, and closing the film only asks it to stop at
 * its next tick (libCriMovie 0x100028b2). That tick kills whatever timer the
 * library started last, so a film opened before it came lost its own timer and
 * the game waited for it without an end. On Windows the tick comes while the
 * next film is still being opened; here it runs before the new timer exists.
 */
static void finish_last_tick(uint32_t proc) {
  if (g_pumping)
    return;
  for (int i = 0; i < MAX_TIMERS; i++)
    if (g_timer[i].used && !g_timer[i].periodic && g_timer[i].proc == proc)
      fire(i);
}

/* The guest's clock, not a private one: see guest_clock.h. Five copies of
   this read CLOCK_MONOTONIC directly, and the guest gates real logic on
   elapsed time, so any two of them disagreeing is a timing bug wearing a
   gameplay bug's clothes. */
void imp_WINMM_timeSetEvent(CPU *C) {
  uint32_t delay = A(0), proc = A(2), user = A(3), flags = A(4);
  int i;

  if ((flags & TIME_CALLBACK_TYPE_MASK) != 0u) {
    /* TIME_CALLBACK_EVENT_SET/PULSE signal an EVENT rather than calling a
       function. Refused by name rather than treated as a function
       callback, which would call whatever the handle happens to be. */
    x2_log_error("winmm: timeSetEvent with callback type 0x%x -- this "
                 "host implements the FUNCTION callback only; the event "
                 "forms would call a handle as if it were code.\n",
                 flags & TIME_CALLBACK_TYPE_MASK);
    ret_std(C, 0, 5);
    return;
  }
  if (!proc) {
    ret_std(C, 0, 5);
    return;
  }
  finish_last_tick(proc);
  for (i = 0; i < MAX_TIMERS; i++)
    if (!g_timer[i].used)
      break;
  if (i == MAX_TIMERS) {
    x2_log_error("winmm: all %d timer slots are live; timeSetEvent "
                 "fails, which is what Windows does when the system is "
                 "out of timers.\n",
                 MAX_TIMERS);
    ret_std(C, 0, 5);
    return;
  }
  memset(&g_timer[i], 0, sizeof g_timer[i]);
  g_timer[i].used = 1;
  g_timer[i].periodic = (flags & TIME_PERIODIC) != 0;
  g_timer[i].proc = proc;
  g_timer[i].user = user;
  g_timer[i].delay_ms = delay ? delay : 1u;
  g_timer[i].due = guest_clock_now_s() + (double)g_timer[i].delay_ms / 1000.0;
  {
    static int said;
    if (!said++)
      x2_log_info("winmm: timeSetEvent(%u ms, %s) -- the callback runs on the "
                  "GUEST's thread from the next pump point (a clock read or a "
                  "sleep), not on a timer thread.\n"
                  "  So its resolution is the poll interval, not %u ms. See "
                  "issue #42; the lateness is reported at exit.\n",
                  delay, g_timer[i].periodic ? "periodic" : "one-shot", delay);
  }
  ret_std(C, (uint32_t)(i + 1), 5);
}

void imp_WINMM_timeKillEvent(CPU *C) {
  uint32_t id = A(0);
  if (id == 0 || id > MAX_TIMERS || !g_timer[id - 1].used) {
    ret_std(C, 97u, 1); /* MMSYSERR_INVALPARAM */
    return;
  }
  g_timer[id - 1].used = 0;
  ret_std(C, TIMERR_NOERROR, 1);
}

namespace x2::native {

/*
 * How long until the earliest timer is due, capped, in milliseconds.
 *
 * A waiting thread has to know this because it is the thread that will PUMP
 * the timer: the wait blocks, the timer's callback is what would end the wait,
 * and nothing else is running to fire it. Waiting a flat second and then
 * pumping made every movie frame cost a second -- 334 frames in 300 seconds,
 * with the guest blocked rather than busy. Sleeping until the callback is
 * actually due is what turns that back into real time.
 *
 * 0 means something is already due. With no timers at all it returns the cap,
 * which is the "nothing to wake up for" answer and not a timer at time zero.
 */
uint32_t winmm_next_due_ms(uint32_t cap) {
  double t = guest_clock_now_s(), best = -1.0;
  int i;
  for (i = 0; i < MAX_TIMERS; i++) {
    if (!g_timer[i].used)
      continue;
    if (best < 0.0 || g_timer[i].due < best)
      best = g_timer[i].due;
  }
  if (best < 0.0)
    return cap;
  if (best <= t)
    return 0;
  {
    double ms = (best - t) * 1000.0;
    return ms >= (double)cap ? cap : (uint32_t)ms;
  }
}

/* For a caller with no instant of its own: read the guest clock, then pump. */
void winmm_timers_pump(void) { winmm_timers_pump_at(guest_clock_now_s()); }

/*
 * Run whatever is due, on the caller's thread, at an instant the caller
 * supplies.
 *
 * Re-entrancy is guarded rather than assumed: the callback is guest code, and
 * guest code asks the time -- which is one of the places this is called from.
 *
 * The instant is a parameter because the busiest caller is
 * QueryPerformanceCounter, which has just read the guest clock to answer the
 * guest. Reading it again here made every QPC two clock reads, and in the
 * browser a clock read is a call out of WebAssembly into JavaScript:
 * `_emscripten_get_now` was 4.19% of the guest worker.
 */
void winmm_timers_pump_at(double t) {
  int i;

  if (g_pumping)
    return;
  g_pumps++;
  for (i = 0; i < MAX_TIMERS; i++) {
    if (!g_timer[i].used || t < g_timer[i].due)
      continue;
    g_late_ms_total += (unsigned long)((t - g_timer[i].due) * 1000.0);
    if (g_timer[i].periodic)
      g_timer[i].due = t + (double)g_timer[i].delay_ms / 1000.0;
    fire(i);
  }
}

/* Fires and pumps so far, for the heartbeat: "is the callback that would end
   this wait running at all" is a liveness question, and answering it only at
   exit means answering it after the run that needed it is over. */
void winmm_counts(unsigned long *fires, unsigned long *pumps, int *live) {
  int i, n = 0;
  for (i = 0; i < MAX_TIMERS; i++)
    if (g_timer[i].used)
      n++;
  if (fires)
    *fires = g_fires;
  if (pumps)
    *pumps = g_pumps;
  if (live)
    *live = n;
}

void winmm_report(void) {
  int i, live = 0, ever = 0;
  for (i = 0; i < MAX_TIMERS; i++) {
    if (g_timer[i].used)
      live++;
    if (g_timer[i].fired)
      ever++;
  }
  if (!g_pumps && !g_fires && !live) {
    x2_log_info("  winmm: no multimedia timer was ever set.\n");
    return;
  }
  x2_log_info(
      "  winmm: %lu timer callback(s) run from %lu pump(s), %d timer(s) "
      "still live\n",
      g_fires, g_pumps, live);
  if (g_fires)
    x2_log_info(
        "         average lateness %lu ms -- these run at the POLL "
        "interval, not at the interval the guest asked for (issue #42)\n",
        g_late_ms_total / g_fires);
  for (i = 0; i < MAX_TIMERS; i++)
    if (g_timer[i].used && !g_timer[i].fired)
      x2_log_info("         timer %d (%u ms) has NEVER fired -- the guest has "
                  "not reached a pump point since it was set, so whatever it "
                  "drives is not happening\n",
                  i + 1, g_timer[i].delay_ms);
}

} // namespace x2::native

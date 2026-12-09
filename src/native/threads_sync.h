/*
 * threads_sync.h -- mutex + condition variable for the guest scheduler.
 *
 * On Windows, MinGW-w64's libwinpthread builds pthread_cond_timedwait on top
 * of coarse GetSystemTimeAsFileTime (15.625 ms tick) while clock_gettime
 * reads GetSystemTimePreciseAsFileTime, inflating every timed wait by up to
 * 16 ms even with timeBeginPeriod(1). Using Win32 CRITICAL_SECTION and
 * CONDITION_VARIABLE passes relative millisecond timeouts directly to the OS.
 */
#pragma once

#include <cstdint>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include "platform_threads.h"
#include "threads_ready.h"
#include <errno.h>
#include <time.h>
#endif

namespace x2::native {

#if defined(_WIN32)

class WaitMutex {
public:
  void lock() { EnterCriticalSection(cs()); }
  bool trylock() { return TryEnterCriticalSection(cs()) != 0; }
  void unlock() { LeaveCriticalSection(cs()); }

  CRITICAL_SECTION *cs() {
    InitOnceExecuteOnce(&once_, init_once, &cs_, nullptr);
    return &cs_;
  }

private:
  static BOOL CALLBACK init_once(PINIT_ONCE, PVOID param, PVOID *) {
    InitializeCriticalSection(static_cast<CRITICAL_SECTION *>(param));
    return TRUE;
  }

  INIT_ONCE once_ = INIT_ONCE_STATIC_INIT;
  CRITICAL_SECTION cs_{};
};

class WaitCond {
public:
  void wait(WaitMutex &mutex) {
    SleepConditionVariableCS(&cv_, mutex.cs(), INFINITE);
  }

  /* Returns true when the wait ended by timeout rather than a wake signal. */
  bool timed_wait_us(WaitMutex &mutex, uint64_t us) {
    DWORD wait_ms = 0u;
    if (us > 0u) {
      const uint64_t rounded_ms =
          (us > UINT64_MAX - 500u) ? (us / 1000u) : ((us + 500u) / 1000u);
      wait_ms = (rounded_ms >= static_cast<uint64_t>(INFINITE))
                    ? (INFINITE - 1u)
                    : static_cast<DWORD>(rounded_ms);
    }
    return !SleepConditionVariableCS(&cv_, mutex.cs(), wait_ms) &&
           GetLastError() == ERROR_TIMEOUT;
  }

  void broadcast() { WakeAllConditionVariable(&cv_); }

private:
  CONDITION_VARIABLE cv_ = CONDITION_VARIABLE_INIT;
};

#else

class WaitMutex {
public:
  void lock() { pthread_mutex_lock(&mu_); }
  bool trylock() { return pthread_mutex_trylock(&mu_) == 0; }
  void unlock() { pthread_mutex_unlock(&mu_); }

  pthread_mutex_t *native() { return &mu_; }

private:
  pthread_mutex_t mu_ = PTHREAD_MUTEX_INITIALIZER;
};

class WaitCond {
public:
  void wait(WaitMutex &mutex) { pthread_cond_wait(&cv_, mutex.native()); }

  /* Returns true when the wait ended by timeout rather than a wake signal. */
  bool timed_wait_us(WaitMutex &mutex, uint64_t us) {
    struct timespec now, ts;
    clock_gettime(CLOCK_REALTIME, &now);
    guest_thread_wait_deadline(&now, us, &ts);
    return pthread_cond_timedwait(&cv_, mutex.native(), &ts) == ETIMEDOUT;
  }

  void broadcast() { pthread_cond_broadcast(&cv_); }

private:
  pthread_cond_t cv_ = PTHREAD_COND_INITIALIZER;
};

#endif

} // namespace x2::native

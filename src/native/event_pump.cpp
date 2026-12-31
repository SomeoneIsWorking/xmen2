#include "event_pump.h"

#include <SDL3/SDL_timer.h>

#include <atomic>

namespace x2::native {
namespace {
std::atomic<bool> g_leaves = false;
bool g_frames_run = false;

void hear_leave() {
  if (g_leaves.exchange(false)) {
    SDL_Event event{};
    event.common.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
    event.common.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&event);
  }
}
} // namespace

void event_pump_leave() { g_leaves = true; }

void event_pump_frame() {
  g_frames_run = true;
  hear_leave();
  SDL_PumpEvents();
}

void event_pump() {
  if (!g_frames_run) {
    SDL_PumpEvents();
  }
}

bool event_pump_next(SDL_Event *event) {
  return SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_EVENT_FIRST,
                        SDL_EVENT_LAST) > 0;
}

} // namespace x2::native

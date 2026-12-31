#include "event_pump.h"

#include <SDL3/SDL_timer.h>

#include <atomic>
#include <cstdint>

namespace x2::native {
namespace {
std::atomic<bool> g_leaves = false;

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

#if defined(__ANDROID__)
namespace {
constexpr std::uint64_t kLongFrameMs = 100u;
std::uint64_t g_frame_at = 0;
} // namespace

void event_pump_frame() {
  hear_leave();
  SDL_PumpEvents();
  /* After the pump, which lasts for as long as the player is away. */
  g_frame_at = SDL_GetTicks();
}

void event_pump() {
  if (SDL_GetTicks() - g_frame_at > kLongFrameMs) {
    SDL_PumpEvents();
  }
}
#else
void event_pump_frame() { hear_leave(); }
void event_pump() { SDL_PumpEvents(); }
#endif

bool event_pump_next(SDL_Event *event) {
  return SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_EVENT_FIRST,
                        SDL_EVENT_LAST) > 0;
}

} // namespace x2::native

/*
 * When the system's events are taken in. On Android the game is stopped inside
 * the pump that hears the player leave, and it can be suspended only at the
 * start of a frame, so the pump is there: one in the middle of a frame does
 * nothing, unless the frame takes long, as one does that loads a level.
 */
#pragma once

#include <SDL3/SDL_events.h>

namespace x2::native {

/* At the start of each of the game's frames. */
void event_pump_frame();
/* The player leaves for another app: heard at the start of the next frame, as
   on Android. From any thread. */
void event_pump_leave();
/* Wherever the game asks for its messages or input. */
void event_pump();
/* The next event, after event_pump. False when there is none. */
bool event_pump_next(SDL_Event *event);

} // namespace x2::native

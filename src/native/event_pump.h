/*
 * When the system's events are taken in: at the start of a frame, and nowhere
 * else once the game runs its frames. On Android the game is stopped inside the
 * pump that hears the player leave, and it can be suspended only between two
 * frames. A frame that loads a level is finished first.
 */
#pragma once

#include <SDL3/SDL_events.h>

namespace x2::native {

/* At the start of each of the game's frames. */
void event_pump_frame();
/* The player leaves for another app, as Android says it: heard at the start of
   the next frame. From any thread. */
void event_pump_leave();
/* Wherever the game asks for its messages or input: takes events in only before
   the first frame. */
void event_pump();
/* The next event, after event_pump. False when there is none. */
bool event_pump_next(SDL_Event *event);

} // namespace x2::native
